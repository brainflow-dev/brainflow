#include <array>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include "notion_osc.h"


class NotionOSCTestBoard : public NotionOSC
{
public:
    NotionOSCTestBoard (int board_id = (int)BoardIds::NOTION_1_BOARD,
        struct BrainFlowInputParams params = BrainFlowInputParams ())
        : NotionOSC (board_id, params)
    {
    }

    using Board::board_descr;
    using Board::prepare_for_acquisition;
    using NotionOSC::handle_packet;
};

class NotionOSCTest : public testing::Test
{
protected:
    NotionOSCTestBoard board;
    std::vector<double> package;

    void SetUp () override
    {
        ASSERT_EQ (board.prepare_for_acquisition (100, nullptr), 0);
        int num_rows = board.board_descr["default"]["num_rows"].get<int> ();
        package.assign (num_rows, 0.0);
    }

    int sample_count ()
    {
        int count = -1;
        EXPECT_EQ (board.get_board_data_count (0, &count), 0);
        return count;
    }

    std::vector<char> build_raw_message (const char *address, const std::vector<float> &eeg,
        const char *timestamp, int32_t package_num, const char *marker)
    {
        std::vector<char> buffer (1024, 0);
        OSCPP::Client::Packet packet (buffer.data (), buffer.size ());
        packet.openMessage (address, eeg.size () + 5).openArray ();
        for (float val : eeg)
        {
            packet.float32 (val);
        }
        packet.closeArray ().string (timestamp).int32 (package_num).string (marker).closeMessage ();
        buffer.resize (packet.size ());
        return buffer;
    }

    void feed_packet (const std::vector<char> &bytes)
    {
        board.handle_packet (package.data (), OSCPP::Server::Packet (bytes.data (), bytes.size ()));
    }
};

TEST_F (NotionOSCTest, ValidPacketParsesAndResetsStaleMarker)
{
    std::vector<float> first_eeg = {1.0f, 2.0f, 3.0f, 4.0f, 5.0f, 6.0f, 7.0f, 8.0f};
    std::vector<float> second_eeg = {9.0f, 10.0f, 11.0f, 12.0f, 13.0f, 14.0f, 15.0f, 16.0f};
    std::vector<float> third_eeg = {17.0f, 18.0f, 19.0f, 20.0f, 21.0f, 22.0f, 23.0f, 24.0f};

    feed_packet (build_raw_message ("/neurosity/dev1/raw", first_eeg, "100.5", 1, "42.5"));
    feed_packet (build_raw_message ("/neurosity/dev1/raw", second_eeg, "101.5", 2, ""));
    feed_packet (build_raw_message ("/neurosity/dev1/raw", third_eeg, "102.5", 3, "not_a_number"));

    ASSERT_EQ (sample_count (), 3);
    int num_rows = board.board_descr["default"]["num_rows"].get<int> ();
    std::vector<double> data (num_rows * 3, -1.0);
    ASSERT_EQ (board.get_board_data (3, 0, data.data ()), 0);

    std::vector<int> eeg_channels =
        board.board_descr["default"]["eeg_channels"].get<std::vector<int>> ();
    int ts_ch = board.board_descr["default"]["timestamp_channel"].get<int> ();
    int pkg_ch = board.board_descr["default"]["package_num_channel"].get<int> ();
    int other_ch = board.board_descr["default"]["other_channels"][0].get<int> ();

    for (size_t i = 0; i < eeg_channels.size (); i++)
    {
        EXPECT_DOUBLE_EQ (data[eeg_channels[i] * 3 + 0], (double)first_eeg[i]);
        EXPECT_DOUBLE_EQ (data[eeg_channels[i] * 3 + 1], (double)second_eeg[i]);
        EXPECT_DOUBLE_EQ (data[eeg_channels[i] * 3 + 2], (double)third_eeg[i]);
    }
    EXPECT_DOUBLE_EQ (data[ts_ch * 3 + 0], 100.5);
    EXPECT_DOUBLE_EQ (data[ts_ch * 3 + 1], 101.5);
    EXPECT_DOUBLE_EQ (data[ts_ch * 3 + 2], 102.5);
    EXPECT_DOUBLE_EQ (data[pkg_ch * 3 + 0], 1.0);
    EXPECT_DOUBLE_EQ (data[pkg_ch * 3 + 1], 2.0);
    EXPECT_DOUBLE_EQ (data[pkg_ch * 3 + 2], 3.0);
    EXPECT_DOUBLE_EQ (data[other_ch * 3 + 0], 42.5);
    EXPECT_DOUBLE_EQ (data[other_ch * 3 + 1], 0.0);
    EXPECT_DOUBLE_EQ (data[other_ch * 3 + 2], 0.0);
}

TEST_F (NotionOSCTest, RejectsTooFewEegChannelsWithoutPushingStaleData)
{
    std::vector<float> valid_eeg = {1.0f, 2.0f, 3.0f, 4.0f, 5.0f, 6.0f, 7.0f, 8.0f};
    std::vector<float> short_eeg = {10.0f, 20.0f, 30.0f};

    feed_packet (build_raw_message ("/neurosity/dev1/raw", valid_eeg, "100.0", 1, "5"));
    feed_packet (build_raw_message ("/neurosity/dev1/raw", short_eeg, "101.0", 2, ""));

    EXPECT_EQ (sample_count (), 1);
}

TEST_F (NotionOSCTest, RejectsTooManyEegChannelsWithoutMutatingBoardDescr)
{
    std::vector<float> oversized_eeg = {
        1.0f, 2.0f, 3.0f, 4.0f, 5.0f, 6.0f, 7.0f, 8.0f, 9.0f, 10.0f};
    std::vector<float> valid_eeg = {1.0f, 2.0f, 3.0f, 4.0f, 5.0f, 6.0f, 7.0f, 8.0f};

    feed_packet (build_raw_message ("/neurosity/dev1/raw", oversized_eeg, "100.0", 1, ""));
    EXPECT_EQ (sample_count (), 0);
    EXPECT_EQ (board.board_descr["default"]["eeg_channels"].size (), 8u);

    feed_packet (build_raw_message ("/neurosity/dev1/raw", valid_eeg, "101.0", 2, ""));
    EXPECT_EQ (sample_count (), 1);
}

TEST_F (NotionOSCTest, BundleSkipsInvalidMessagesAndPushesValidOnes)
{
    std::vector<char> buffer (2048, 0);
    OSCPP::Client::Packet packet (buffer.data (), buffer.size ());
    packet.openBundle (1);

    // Invalid message with 9 EEG channels
    packet.openMessage ("/neurosity/dev1/raw", 9 + 5).openArray ();
    for (int i = 0; i < 9; i++)
    {
        packet.float32 ((float)i);
    }
    packet.closeArray ().string ("100.0").int32 (1).string ("").closeMessage ();

    // Valid message with 8 EEG channels
    packet.openMessage ("/neurosity/dev1/raw", 8 + 5).openArray ();
    for (int i = 0; i < 8; i++)
    {
        packet.float32 ((float)(i + 1));
    }
    packet.closeArray ().string ("101.0").int32 (2).string ("7").closeMessage ();

    packet.closeBundle ();
    buffer.resize (packet.size ());

    feed_packet (buffer);
    EXPECT_EQ (sample_count (), 1);
    EXPECT_EQ (board.board_descr["default"]["eeg_channels"].size (), 8u);
}
