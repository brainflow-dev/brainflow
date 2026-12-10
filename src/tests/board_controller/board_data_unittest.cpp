#include <climits>
#include <vector>

#include <gtest/gtest.h>

#include "board.h"


class BoardDataTestBoard : public Board
{
public:
    BoardDataTestBoard () : Board ((int)BoardIds::SYNTHETIC_BOARD, BrainFlowInputParams ())
    {
        skip_logs = true;
    }

    int prepare_session () override
    {
        return (int)BrainFlowExitCodes::STATUS_OK;
    }

    int start_stream (int, const char *) override
    {
        return (int)BrainFlowExitCodes::STATUS_OK;
    }

    int stop_stream () override
    {
        return (int)BrainFlowExitCodes::STATUS_OK;
    }

    int release_session () override
    {
        return (int)BrainFlowExitCodes::STATUS_OK;
    }

    int config_board (std::string, std::string &) override
    {
        return (int)BrainFlowExitCodes::STATUS_OK;
    }

    int prepare_buffer (int buffer_size)
    {
        return prepare_for_acquisition (buffer_size, nullptr);
    }

    int default_num_rows ()
    {
        return (int)board_descr["default"]["num_rows"];
    }

    void add_sample (double *sample)
    {
        push_package (sample);
    }
};


TEST (BoardDataTest, GetCurrentBoardData_MaximumRequest_CopiesOnlyAvailableSamples)
{
    BoardDataTestBoard board;
    ASSERT_EQ (board.prepare_buffer (2), (int)BrainFlowExitCodes::STATUS_OK);

    int num_rows = board.default_num_rows ();
    std::vector<double> sample (num_rows);
    for (int i = 0; i < num_rows; i++)
    {
        sample[i] = (double)i;
    }
    board.add_sample (sample.data ());

    std::vector<double> output (num_rows);
    int returned_samples = -1;
    EXPECT_EQ (board.get_current_board_data (
                   INT_MAX, (int)BrainFlowPresets::DEFAULT_PRESET, output.data (), &returned_samples),
        (int)BrainFlowExitCodes::STATUS_OK);
    EXPECT_EQ (returned_samples, 1);
    EXPECT_EQ (output, sample);
}

TEST (BoardDataTest, GetCurrentBoardData_NegativeRequest_ReturnsInvalidArguments)
{
    BoardDataTestBoard board;
    ASSERT_EQ (board.prepare_buffer (2), (int)BrainFlowExitCodes::STATUS_OK);

    std::vector<double> output (board.default_num_rows ());
    int returned_samples = -1;
    EXPECT_EQ (board.get_current_board_data (
                   -1, (int)BrainFlowPresets::DEFAULT_PRESET, output.data (), &returned_samples),
        (int)BrainFlowExitCodes::INVALID_ARGUMENTS_ERROR);
    EXPECT_EQ (returned_samples, -1);
}

TEST (BoardDataTest, GetCurrentBoardData_ZeroRequest_ReturnsEmptyData)
{
    BoardDataTestBoard board;
    ASSERT_EQ (board.prepare_buffer (2), (int)BrainFlowExitCodes::STATUS_OK);

    std::vector<double> output (board.default_num_rows ());
    int returned_samples = -1;
    EXPECT_EQ (board.get_current_board_data (
                   0, (int)BrainFlowPresets::DEFAULT_PRESET, output.data (), &returned_samples),
        (int)BrainFlowExitCodes::STATUS_OK);
    EXPECT_EQ (returned_samples, 0);
}
