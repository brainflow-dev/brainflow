#include <stdint.h>
#include <string.h>
#include <vector>

#include "notion_osc.h"

#ifndef _WIN32
#include <errno.h>
#endif

#include <iostream>


NotionOSC::NotionOSC (int board_id, struct BrainFlowInputParams params) : Board (board_id, params)
{
    socket = NULL;
    keep_alive = false;
    initialized = false;
    state = (int)BrainFlowExitCodes::SYNC_TIMEOUT_ERROR;
}

NotionOSC::~NotionOSC ()
{
    skip_logs = true;
    release_session ();
}

int NotionOSC::prepare_session ()
{
    if (initialized)
    {
        safe_logger (spdlog::level::info, "Session is already prepared");
        return (int)BrainFlowExitCodes::STATUS_OK;
    }
    int port = 9000;
    if (params.ip_port != 0)
    {
        port = params.ip_port;
    }
    safe_logger (spdlog::level::debug, "Use IP port {}", port);

    socket = new BroadCastClient (port);
    int res = socket->init ();
    if (res != (int)BroadCastClientReturnCodes::STATUS_OK)
    {
        safe_logger (spdlog::level::err, "failed to init socket: {}", res);
        delete socket;
        socket = NULL;
        return (int)BrainFlowExitCodes::GENERAL_ERROR;
    }
    initialized = true;
    return (int)BrainFlowExitCodes::STATUS_OK;
}

int NotionOSC::config_board (std::string config, std::string &response)
{
    safe_logger (spdlog::level::err, "Notion OSC doesnt support config_board");
    return (int)BrainFlowExitCodes::UNSUPPORTED_BOARD_ERROR;
}

int NotionOSC::start_stream (int buffer_size, const char *streamer_params)
{
    if (!initialized)
    {
        safe_logger (spdlog::level::err, "You need to call prepare_session before config_board");
        return (int)BrainFlowExitCodes::BOARD_NOT_CREATED_ERROR;
    }
    if (keep_alive)
    {
        safe_logger (spdlog::level::err, "Streaming thread already running");
        return (int)BrainFlowExitCodes::STREAM_ALREADY_RUN_ERROR;
    }
    int res = prepare_for_acquisition (buffer_size, streamer_params);
    if (res != (int)BrainFlowExitCodes::STATUS_OK)
    {
        return res;
    }

    keep_alive = true;
    streaming_thread = std::thread ([this] { this->read_thread (); });
    // wait for data to ensure that everything is okay
    std::unique_lock<std::mutex> lk (this->m);
    auto sec = std::chrono::seconds (1);
    if (cv.wait_for (lk, 5 * sec,
            [this] { return this->state != (int)BrainFlowExitCodes::SYNC_TIMEOUT_ERROR; }))
    {
        return state;
    }
    else
    {
        safe_logger (spdlog::level::err, "no data received in 5sec, stopping thread");
        this->stop_stream ();
        return (int)BrainFlowExitCodes::BOARD_NOT_READY_ERROR;
    }
}

int NotionOSC::stop_stream ()
{
    if (keep_alive)
    {
        keep_alive = false;
        streaming_thread.join ();
        state = (int)BrainFlowExitCodes::SYNC_TIMEOUT_ERROR;
        return (int)BrainFlowExitCodes::STATUS_OK;
    }
    else
    {
        return (int)BrainFlowExitCodes::STREAM_THREAD_IS_NOT_RUNNING;
    }
}

int NotionOSC::release_session ()
{
    if (initialized)
    {
        if (keep_alive)
        {
            stop_stream ();
        }
        free_packages ();
        initialized = false;
        if (socket)
        {
            socket->close ();
            delete socket;
            socket = NULL;
        }
    }
    return (int)BrainFlowExitCodes::STATUS_OK;
}

void NotionOSC::read_thread ()
{
    int res;
    constexpr int max_package_size = 8192;
    unsigned char b[max_package_size];
    int num_rows = board_descr["default"]["num_rows"];
    double *package = new double[num_rows];
    for (int i = 0; i < num_rows; i++)
    {
        package[i] = 0.0;
    }

    while (keep_alive)
    {
        res = socket->recv (b, max_package_size);
        if (res <= 0)
        {
            if (res == -1)
            {
#ifdef _WIN32
                safe_logger (spdlog::level::err, "WSAGetLastError is {}", WSAGetLastError ());
#else
                safe_logger (spdlog::level::err, "errno {} message {}", errno, strerror (errno));
#endif
            }
            continue;
        }
        else
        {
            if (state != (int)BrainFlowExitCodes::STATUS_OK)
            {
                safe_logger (spdlog::level::info,
                    "received first package with {} bytes streaming is started", res);
                {
                    std::lock_guard<std::mutex> lk (m);
                    state = (int)BrainFlowExitCodes::STATUS_OK;
                }
                cv.notify_one ();
                safe_logger (spdlog::level::debug, "start streaming");
            }
            try
            {
                handle_packet (package, OSCPP::Server::Packet (b, res));
            }
            catch (...)
            {
                // do nothing
            }
        }
    }
    delete[] package;
}

void NotionOSC::handle_packet (double *package, const OSCPP::Server::Packet &packet)
{
    if (packet.isBundle ())
    {
        OSCPP::Server::Bundle bundle (packet);
        OSCPP::Server::PacketStream packets (bundle.packets ());
        while (!packets.atEnd ())
        {
            handle_packet (package, packets.next ());
        }
    }
    else
    {
        OSCPP::Server::Message msg (packet);
        std::string msg_address = std::string (msg.address ());
        OSCPP::Server::ArgStream args (msg.args ());
        if ((msg_address.size () > 3) &&
            (msg_address.compare (msg_address.size () - 3, 3, "raw") == 0))
        {
            // check serial number if provided
            if (!params.serial_number.empty ())
            {
                if (msg_address.find (params.serial_number) == std::string::npos)
                {
                    safe_logger (spdlog::level::trace,
                        "found package from different device. Check provided serial number");
                    return;
                }
            }

            // parse data
            try
            {
                const json &default_descr = board_descr.at ("default");
                const std::vector<int> eeg_channels =
                    default_descr.at ("eeg_channels").get<std::vector<int>> ();
                const int num_rows = default_descr.at ("num_rows").get<int> ();
                const int timestamp_channel = default_descr.at ("timestamp_channel").get<int> ();
                const int package_num_channel =
                    default_descr.at ("package_num_channel").get<int> ();
                const int other_channel = default_descr.at ("other_channels").at (0).get<int> ();

                OSCPP::Server::ArgStream eeg_data (args.array ());
                std::vector<double> eeg_values;
                eeg_values.reserve (eeg_channels.size ());
                while (!eeg_data.atEnd ())
                {
                    if (eeg_values.size () >= eeg_channels.size ())
                    {
                        safe_logger (spdlog::level::trace,
                            "wrong format for eeg data, must be {} values, found more",
                            eeg_channels.size ());
                        return;
                    }
                    eeg_values.push_back ((double)eeg_data.float32 ());
                }
                if (eeg_values.size () != eeg_channels.size ())
                {
                    safe_logger (spdlog::level::trace,
                        "wrong format for eeg data, must be {} values, found {}",
                        eeg_channels.size (), eeg_values.size ());
                    return;
                }
                std::string timestamp_str = args.string ();
                double timestamp = std::stod (timestamp_str);
                double package_num = (double)args.int32 ();
                std::string marker = std::string (args.string ());
                double marker_value = 0.0;
                if (!marker.empty ())
                {
                    try
                    {
                        marker_value = std::stod (marker);
                    }
                    catch (...)
                    {
                        safe_logger (
                            spdlog::level::err, "For BrainFlow marker should be numeric value.");
                    }
                }
                for (int i = 0; i < num_rows; i++)
                {
                    package[i] = 0.0;
                }
                for (size_t i = 0; i < eeg_channels.size (); i++)
                {
                    package[eeg_channels[i]] = eeg_values[i];
                }
                package[timestamp_channel] = timestamp;
                package[package_num_channel] = package_num;
                package[other_channel] = marker_value;
                push_package (package);
            }
            catch (std::exception &e)
            {
                safe_logger (
                    spdlog::level::trace, "Exception in parsing OSC packet: {}", e.what ());
            }
        }
        else
        {
            safe_logger (spdlog::level::trace, "Unknown msg: {}", msg_address.c_str ());
        }
    }
}
