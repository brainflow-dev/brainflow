import time
from pathlib import Path
from tempfile import TemporaryDirectory

import numpy as np

from brainflow.board_shim import BoardIds, BoardShim, BrainFlowInputParams
from brainflow.data_filter import DataFilter


def main():
    source = BoardIds.SYNTHETIC_BOARD
    marker = BoardShim.get_marker_channel(source)
    timestamp = BoardShim.get_timestamp_channel(source)
    eeg = BoardShim.get_eeg_channels(source)[0]
    samples = np.zeros((BoardShim.get_num_rows(source), 4))
    samples[marker] = [17, -23, 0, 0]
    samples[eeg] = [101, 102, 103, 104]
    # Leave time to queue a marker before the second recorded sample.
    samples[timestamp] = 1700000000 + np.array([0, 2.0, 2.01, 2.02])

    with TemporaryDirectory() as directory:
        params = BrainFlowInputParams()
        params.master_board = source
        params.file = str(Path(directory) / 'playback.tsv')
        DataFilter.write_file(samples, params.file, 'w')
        board = BoardShim(BoardIds.PLAYBACK_FILE_BOARD, params)
        board.prepare_session()
        try:
            board.start_stream()
            board.insert_marker(42)
            deadline = time.monotonic() + 10
            while board.get_board_data_count() < samples.shape[1] and time.monotonic() < deadline:
                time.sleep(0.01)
            board.stop_stream()
            replayed = board.get_board_data()
        finally:
            board.release_session()

    np.testing.assert_array_equal(replayed[eeg], samples[eeg])
    np.testing.assert_array_equal(replayed[marker], [17, -23, 42, 0])


if __name__ == '__main__':
    main()
