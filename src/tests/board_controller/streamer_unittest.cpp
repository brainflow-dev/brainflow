#include <string>

#include <gtest/gtest.h>

#include "brainflow_constants.h"
#include "file_streamer.h"
#include "multicast_streamer.h"
#include "plotjuggler_udp_streamer.h"


TEST (StreamerTest, StoresLongFileParametersWithoutTruncation)
{
    const std::string file_name (1024, 'f');
    const std::string file_mode (1024, 'w');
    FileStreamer streamer (file_name.c_str (), file_mode.c_str (), 2);

    EXPECT_TRUE (streamer.check_equals ("file", file_name, file_mode));
    EXPECT_EQ (
        streamer.init_streamer (), (int)BrainFlowExitCodes::INVALID_ARGUMENTS_ERROR);
}

TEST (StreamerTest, RejectsLongMulticastAddressSafely)
{
    const std::string ip (1024, '1');
    MultiCastStreamer streamer (ip.c_str (), 6677, 2);

    EXPECT_TRUE (streamer.check_equals ("streaming_board", ip, "6677"));
    EXPECT_EQ (streamer.init_streamer (), (int)BrainFlowExitCodes::GENERAL_ERROR);
}

TEST (StreamerTest, RejectsLongPlotjugglerAddressSafely)
{
    const std::string ip (1024, '1');
    const json preset_descr = {{"num_rows", 2}, {"name", "test"}};
    PlotJugglerUDPStreamer streamer (ip.c_str (), 6677, preset_descr);

    EXPECT_TRUE (streamer.check_equals ("plotjuggler_udp", ip, "6677"));
    EXPECT_EQ (streamer.init_streamer (), (int)BrainFlowExitCodes::GENERAL_ERROR);
}

TEST (StreamerTest, PreservesOrdinaryStreamerIdentity)
{
    const json preset_descr = {{"num_rows", 2}, {"name", "test"}};
    FileStreamer file_streamer ("brainflow.csv", "w", 2);
    MultiCastStreamer multicast_streamer ("239.255.255.255", 6677, 2);
    PlotJugglerUDPStreamer plotjuggler_streamer ("255.255.255.255", 6677, preset_descr);

    EXPECT_TRUE (file_streamer.check_equals ("file", "brainflow.csv", "w"));
    EXPECT_TRUE (
        multicast_streamer.check_equals ("streaming_board", "239.255.255.255", "6677"));
    EXPECT_TRUE (
        plotjuggler_streamer.check_equals ("plotjuggler_udp", "255.255.255.255", "6677"));
}
