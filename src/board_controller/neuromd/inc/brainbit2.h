#pragma once

#include <atomic>
#include <mutex>

#include "board.h"
#include "brainbit2_sdk.h"

class BrainBit2Library;

class BrainBit2 : public Board
{
public:
    BrainBit2 (struct BrainFlowInputParams params);
    ~BrainBit2 () override;
    int prepare_session () override;
    int start_stream (int buffer_size, const char *streamer_params) override;
    int stop_stream () override;
    int release_session () override;
    int config_board (std::string config, std::string &response) override;

private:
    enum class Mode
    {
        idle,
        signal,
        resistance
    };

    std::shared_ptr<BrainBit2Library> library;
    neurosdk2::Api sdk {};
    neurosdk2::SensorScanner *scanner = nullptr;
    neurosdk2::Sensor *sensor = nullptr;
    void *signal_listener = nullptr;
    void *resist_listener = nullptr;
    void *battery_listener = nullptr;
    std::atomic<int32_t> battery {-1};
    bool streaming = false;
    Mode mode = Mode::idle;
    std::mutex callback_mutex;

    bool load_sdk ();
    int find_sensor (neurosdk2::SensorInfo &info);
    int set_mode (Mode next);
    template <typename Packet>
    void receive (Mode source, const Packet *data, int32_t count);
};
