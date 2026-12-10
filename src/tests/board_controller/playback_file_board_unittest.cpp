#include <cstdio>
#include <fstream>
#include <string>

#include <gtest/gtest.h>

#include "playback_file_board.h"


namespace
{
    class TemporaryPlaybackFile
    {
    public:
        TemporaryPlaybackFile (const std::string &name, const std::string &contents)
        {
            path = testing::TempDir ();
            if ((!path.empty ()) && (path.back () != '/') && (path.back () != '\\'))
            {
                path += '/';
            }
            path += name;

            std::ofstream stream (path, std::ios::binary);
            stream << contents;
            created = stream.good ();
        }

        ~TemporaryPlaybackFile ()
        {
            std::remove (path.c_str ());
        }

        std::string path;
        bool created;
    };

    BrainFlowInputParams playback_params (const std::string &path)
    {
        BrainFlowInputParams params;
        params.file = path;
        params.master_board = (int)BoardIds::SYNTHETIC_BOARD;
        return params;
    }
} // namespace

TEST (PlaybackFileBoardTest, RejectsEmptyPlaybackFile)
{
    TemporaryPlaybackFile file ("brainflow_empty_playback_file.csv", "");
    ASSERT_TRUE (file.created);
    PlaybackFileBoard board (playback_params (file.path));

    EXPECT_EQ (board.prepare_session (), (int)BrainFlowExitCodes::INVALID_ARGUMENTS_ERROR);
}

TEST (PlaybackFileBoardTest, AcceptsNonemptyPlaybackFileWithoutTrailingNewline)
{
    TemporaryPlaybackFile file ("brainflow_nonempty_playback_file.csv", "1,2,3");
    ASSERT_TRUE (file.created);
    PlaybackFileBoard board (playback_params (file.path));

    EXPECT_EQ (board.prepare_session (), (int)BrainFlowExitCodes::STATUS_OK);
}
