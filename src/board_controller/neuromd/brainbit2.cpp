#include <algorithm>
#include <chrono>
#include <cstring>
#include <thread>

#include "brainbit2.h"
#include "get_dll_dir.h"
#include "runtime_dll_loader.h"
#include "timestamp.h"

#ifdef __APPLE__
#include <TargetConditionals.h>
#endif

#if defined(__linux__) && defined(__GLIBC__) && defined(__x86_64__) && !defined(__ANDROID__)
#include <link.h>
#define BRAINBIT2_LINUX
#endif

using namespace neurosdk2;

#ifdef BRAINBIT2_LINUX
// NeuroSDK2 for Linux is built with libstdc++ and also depends on libc++abi.
// Give the SDK a private link namespace rooted at libstdc++ so both sides of
// its Bluetooth error handling use the same C++ exception runtime.
class BrainBit2Library
{
public:
    explicit BrainBit2Library (const std::string &dir) : directory (dir)
    {
    }

    bool load_library ()
    {
        if (!runtime)
        {
            runtime = dlmopen (LM_ID_NEWLM, "libstdc++.so.6", RTLD_NOW | RTLD_LOCAL);
        }
        Lmid_t ns;
        if (!handle && runtime && dlinfo (runtime, RTLD_DI_LMID, &ns) == 0)
        {
            if (!abi)
            {
                abi = dlmopen (ns, (directory + "libneurosdk2-cxxabi.so").c_str (), RTLD_NOW);
            }
            if (abi)
            {
                handle = dlmopen (ns, (directory + "libneurosdk2.so").c_str (), RTLD_NOW);
            }
        }
        return handle != nullptr;
    }

    void *get_address (const char *name)
    {
        return dlsym (handle, name);
    }

    ~BrainBit2Library ()
    {
        if (handle)
        {
            dlclose (handle);
        }
        if (abi)
        {
            dlclose (abi);
        }
        if (runtime)
        {
            dlclose (runtime);
        }
    }

private:
    std::string directory;
    void *runtime = nullptr;
    void *abi = nullptr;
    void *handle = nullptr;
};
#else
class BrainBit2Library : public DLLLoader
{
public:
    using DLLLoader::DLLLoader;
};
#endif

namespace
{
    const char *sdk_name ()
    {
#if defined(_WIN64) && defined(_M_X64)
        return "neurosdk2-x64.dll";
#elif defined(_WIN32) && defined(_M_IX86)
        return "neurosdk2-x32.dll";
#elif defined(__APPLE__) && TARGET_OS_OSX
        return "libneurosdk2.dylib";
#elif defined(BRAINBIT2_LINUX)
        return "libneurosdk2.so";
#else
        return nullptr;
#endif
    }
}

BrainBit2::BrainBit2 (struct BrainFlowInputParams params)
    : Board ((int)BoardIds::BRAINBIT_2_BOARD, params)
{
}

BrainBit2::~BrainBit2 ()
{
    skip_logs = true;
    release_session ();
}

bool BrainBit2::load_sdk ()
{
    char directory[4096] {};
    if (!get_dll_path (directory) || !directory[0])
    {
        safe_logger (spdlog::level::err, "Cannot locate the BoardController library directory.");
        return false;
    }
#ifdef BRAINBIT2_LINUX
    // GLib registers the vendor's D-Bus types once for the lifetime of this namespace.
    static auto linux_library = std::make_shared<BrainBit2Library> (directory);
    library = linux_library;
#else
    std::string sdk_path = std::string (directory) + sdk_name ();
    library = std::make_shared<BrainBit2Library> (sdk_path.c_str ());
#endif
    if (!library->load_library ())
    {
#ifdef BRAINBIT2_LINUX
        const char *error = dlerror ();
        safe_logger (
            spdlog::level::err, "Cannot load NeuroSDK2: {}", error ? error : "unknown error");
#endif
        return false;
    }
#define LOAD_SDK_FUNCTION(name)                                                                    \
    sdk.name = reinterpret_cast<decltype (sdk.name)> (library->get_address (#name));               \
    if (!sdk.name)                                                                                 \
    {                                                                                              \
        safe_logger (spdlog::level::err, "NeuroSDK2 is missing {}", #name);                        \
        return false;                                                                              \
    }
    LOAD_SDK_FUNCTION (createScanner)
    LOAD_SDK_FUNCTION (freeScanner)
    LOAD_SDK_FUNCTION (startScanner)
    LOAD_SDK_FUNCTION (stopScanner)
    LOAD_SDK_FUNCTION (sensorsScanner)
    LOAD_SDK_FUNCTION (createSensor)
    LOAD_SDK_FUNCTION (freeSensor)
    LOAD_SDK_FUNCTION (disconnectSensor)
    LOAD_SDK_FUNCTION (getChannelsCountSensor)
    LOAD_SDK_FUNCTION (execCommandSensor)
    LOAD_SDK_FUNCTION (addSignalCallbackBrainBit2)
    LOAD_SDK_FUNCTION (removeSignalCallbackBrainBit2)
    LOAD_SDK_FUNCTION (addResistCallbackBrainBit2)
    LOAD_SDK_FUNCTION (removeResistCallbackBrainBit2)
    LOAD_SDK_FUNCTION (addBatteryCallback)
    LOAD_SDK_FUNCTION (removeBatteryCallback)
    LOAD_SDK_FUNCTION (readBattPowerSensor)
#undef LOAD_SDK_FUNCTION
    return true;
}

int BrainBit2::find_sensor (SensorInfo &info)
{
    OpStatus status {};
    SensorFamily families[] = {SensorLEBrainBit2, SensorLEBrainBitFlex};
    scanner = sdk.createScanner (families, 2, &status);
    if (!scanner || !status.Success || !sdk.startScanner (scanner, &status, 1))
    {
        safe_logger (spdlog::level::err, "BrainBit 2 discovery failed: {}", status.ErrorMsg);
        return (int)BrainFlowExitCodes::BOARD_NOT_READY_ERROR;
    }

    auto deadline = std::chrono::steady_clock::now () +
        std::chrono::seconds (params.timeout ? params.timeout : 15);
    int result = (int)BrainFlowExitCodes::SYNC_TIMEOUT_ERROR;
    do
    {
        SensorInfo devices[64] {};
        int32_t count = sizeof (devices) / sizeof (devices[0]);
        if (!sdk.sensorsScanner (scanner, devices, &count, &status) || count < 0 || count > 64)
        {
            safe_logger (spdlog::level::err, "Cannot list BrainBit 2 sensors: {}", status.ErrorMsg);
            result = (int)BrainFlowExitCodes::BOARD_NOT_READY_ERROR;
            break;
        }
        auto match = std::find_if (devices, devices + count,
            [this] (const SensorInfo &device)
            {
                return (device.SensFamily == SensorLEBrainBit2 ||
                           device.SensFamily == SensorLEBrainBitFlex) &&
                    (params.serial_number.empty () ||
                        (params.serial_number.size () <= sizeof (device.SerialNumber) &&
                            std::strncmp (params.serial_number.c_str (), device.SerialNumber,
                                sizeof (device.SerialNumber)) == 0));
            });
        if (match != devices + count)
        {
            info = *match;
            result = (int)BrainFlowExitCodes::STATUS_OK;
            break;
        }
        std::this_thread::sleep_for (std::chrono::milliseconds (100));
    } while (std::chrono::steady_clock::now () < deadline);

    if (!sdk.stopScanner (scanner, &status))
    {
        safe_logger (spdlog::level::err, "Cannot stop BrainBit 2 discovery: {}", status.ErrorMsg);
        return (int)BrainFlowExitCodes::BOARD_NOT_READY_ERROR;
    }
    return result;
}

int BrainBit2::prepare_session ()
{
    if (sensor)
    {
        return (int)BrainFlowExitCodes::STATUS_OK;
    }
    if (params.timeout < 0 || params.timeout > 600)
    {
        return (int)BrainFlowExitCodes::INVALID_ARGUMENTS_ERROR;
    }
    if (!sdk_name () || !load_sdk ())
    {
        safe_logger (
            spdlog::level::err, "Cannot load the bundled BrainBit NeuroSDK2 runtime on this platform.");
        return (int)BrainFlowExitCodes::UNSUPPORTED_BOARD_ERROR;
    }

    SensorInfo device {};
    int result = find_sensor (device);
    if (result != (int)BrainFlowExitCodes::STATUS_OK)
    {
        return result;
    }
    OpStatus status {};
    sensor = sdk.createSensor (scanner, device, &status);
    if (!sensor || !status.Success)
    {
        safe_logger (spdlog::level::err, "Cannot connect to BrainBit 2: {}", status.ErrorMsg);
        return (int)BrainFlowExitCodes::BOARD_NOT_READY_ERROR;
    }
    if (sdk.getChannelsCountSensor (sensor) != 4)
    {
        safe_logger (spdlog::level::err, "BRAINBIT_2_BOARD requires a four-channel sensor.");
        return (int)BrainFlowExitCodes::UNSUPPORTED_BOARD_ERROR;
    }

    auto signal = [] (Sensor *, SignalChannelsData *data, int32_t count, void *user)
    { static_cast<BrainBit2 *> (user)->receive (Mode::signal, data, count); };
    auto resist = [] (Sensor *, ResistRefChannelsData *data, int32_t count, void *user)
    { static_cast<BrainBit2 *> (user)->receive (Mode::resistance, data, count); };
    auto charge = [] (Sensor *, int32_t level, void *user)
    { static_cast<BrainBit2 *> (user)->battery = level; };
    int32_t level = -1;
    if (sdk.readBattPowerSensor (sensor, &level, &status))
    {
        battery = level;
    }
    if (!sdk.addSignalCallbackBrainBit2 (sensor, signal, &signal_listener, this, &status) ||
        !sdk.addResistCallbackBrainBit2 (sensor, resist, &resist_listener, this, &status) ||
        !sdk.addBatteryCallback (sensor, charge, &battery_listener, this, &status))
    {
        safe_logger (
            spdlog::level::err, "Cannot register BrainBit 2 callbacks: {}", status.ErrorMsg);
        return (int)BrainFlowExitCodes::BOARD_NOT_READY_ERROR;
    }
    return (int)BrainFlowExitCodes::STATUS_OK;
}

template <typename Packet>
void BrainBit2::receive (Mode source, const Packet *data, int32_t count)
{
    double received = get_timestamp ();
    std::lock_guard<std::mutex> lock (callback_mutex);
    if (mode != source || !data || count <= 0)
    {
        return;
    }
    const auto &descr = board_descr.at ("default");
    const bool eeg = source == Mode::signal;
    const auto &channels = descr.at (eeg ? "eeg_channels" : "resistance_channels");
    const int rate = descr.at ("sampling_rate");
    std::vector<double> sample (
        descr.at ("num_rows").get<int> (), std::numeric_limits<double>::quiet_NaN ());
    for (int32_t i = 0; i < count; i++)
    {
        if (!data[i].Samples || data[i].SzSamples != channels.size ())
        {
            continue;
        }
        sample[descr.at ("package_num_channel").get<int> ()] = data[i].PackNum;
        sample[descr.at ("battery_channel").get<int> ()] = battery.load ();
        sample[descr.at ("timestamp_channel").get<int> ()] =
            eeg ? received - double (count - 1 - i) / rate : received;
        for (size_t ch = 0; ch < channels.size (); ch++)
        {
            sample[channels[ch].get<int> ()] = data[i].Samples[ch] * (eeg ? 1e6 : 1.0);
        }
        push_package (sample.data ());
    }
}

int BrainBit2::set_mode (Mode next)
{
    if (mode == next)
    {
        return (int)BrainFlowExitCodes::STATUS_OK;
    }
    OpStatus status {};
    if (mode != Mode::idle)
    {
        SensorCommand stop = mode == Mode::signal ? CommandStopSignal : CommandStopResist;
        if (!sdk.execCommandSensor (sensor, stop, &status))
        {
            safe_logger (
                spdlog::level::err, "Cannot stop BrainBit 2 acquisition: {}", status.ErrorMsg);
            return (int)BrainFlowExitCodes::BOARD_WRITE_ERROR;
        }
    }
    {
        // The SDK may deliver samples from inside the start command.
        std::lock_guard<std::mutex> lock (callback_mutex);
        mode = next;
    }
    if (next != Mode::idle)
    {
        SensorCommand start = next == Mode::signal ? CommandStartSignal : CommandStartResist;
        if (!sdk.execCommandSensor (sensor, start, &status))
        {
            std::lock_guard<std::mutex> lock (callback_mutex);
            mode = Mode::idle;
            safe_logger (
                spdlog::level::err, "Cannot start BrainBit 2 acquisition: {}", status.ErrorMsg);
            return (int)BrainFlowExitCodes::BOARD_WRITE_ERROR;
        }
    }
    return (int)BrainFlowExitCodes::STATUS_OK;
}

int BrainBit2::start_stream (int buffer_size, const char *streamer_params)
{
    if (streaming)
    {
        return (int)BrainFlowExitCodes::STREAM_ALREADY_RUN_ERROR;
    }
    int result = prepare_for_acquisition (buffer_size, streamer_params);
    if (result == (int)BrainFlowExitCodes::STATUS_OK)
    {
        result = set_mode (Mode::signal);
        streaming = result == (int)BrainFlowExitCodes::STATUS_OK;
    }
    return result;
}

int BrainBit2::config_board (std::string config, std::string &response)
{
    if (!streaming)
    {
        return (int)BrainFlowExitCodes::STREAM_THREAD_IS_NOT_RUNNING;
    }
    if (config == "CommandStartSignal")
        return set_mode (Mode::signal);
    if (config == "CommandStartResist")
        return set_mode (Mode::resistance);
    if ((config == "CommandStopSignal" && mode != Mode::resistance) ||
        (config == "CommandStopResist" && mode != Mode::signal))
        return set_mode (Mode::idle);
    return (int)BrainFlowExitCodes::INVALID_ARGUMENTS_ERROR;
}

int BrainBit2::stop_stream ()
{
    if (!streaming)
    {
        return (int)BrainFlowExitCodes::STREAM_THREAD_IS_NOT_RUNNING;
    }
    int result = set_mode (Mode::idle);
    if (result == (int)BrainFlowExitCodes::STATUS_OK)
    {
        streaming = false;
    }
    return result;
}

int BrainBit2::release_session ()
{
    int result = streaming ? stop_stream () : (int)BrainFlowExitCodes::STATUS_OK;
    {
        std::lock_guard<std::mutex> lock (callback_mutex);
        mode = Mode::idle;
    }
    if (signal_listener)
        sdk.removeSignalCallbackBrainBit2 (signal_listener);
    if (resist_listener)
        sdk.removeResistCallbackBrainBit2 (resist_listener);
    if (battery_listener)
        sdk.removeBatteryCallback (battery_listener);
    signal_listener = resist_listener = battery_listener = nullptr;
    if (sensor)
    {
        OpStatus status {};
        sdk.disconnectSensor (sensor, &status);
        sdk.freeSensor (sensor);
        sensor = nullptr;
    }
    if (scanner)
    {
        sdk.freeScanner (scanner);
        scanner = nullptr;
    }
    streaming = false;
    battery = -1;
    library.reset ();
    free_packages ();
    return result;
}
