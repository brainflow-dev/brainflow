import time

import numpy as np

from brainflow.board_shim import BoardShim, BrainFlowInputParams, BoardIds, BrainFlowPresets
from brainflow.data_filter import DataFilter


def main():
    BoardShim.enable_dev_board_logger()

    # use synthetic board for demo
    params = BrainFlowInputParams()
    board_id = BoardIds.SYNTHETIC_BOARD.value

    presets = BoardShim.get_board_presets(board_id)
    print (presets)
    
    board = BoardShim(board_id, params)
    board.prepare_session()
    board.start_stream()
    time.sleep(10)
    board.stop_stream()

    latest_by_preset = {}
    for preset in (BrainFlowPresets.DEFAULT_PRESET, BrainFlowPresets.AUXILIARY_PRESET):
        count = board.get_board_data_count(preset)
        rows = BoardShim.get_num_rows(board_id, preset)
        assert count > 0
        latest = board.get_current_board_data(count + 1, preset)
        assert latest.shape == (rows, count)
        assert latest.dtype == np.float64
        assert latest.flags.c_contiguous
        assert board.get_board_data_count(preset) == count
        np.testing.assert_array_equal(board.get_current_board_data(1, preset), latest[:, -1:])
        latest_by_preset[preset] = latest

    data_default = board.get_board_data(preset=BrainFlowPresets.DEFAULT_PRESET)
    data_aux = board.get_board_data(preset=BrainFlowPresets.AUXILIARY_PRESET)
    for preset, data in ((BrainFlowPresets.DEFAULT_PRESET, data_default),
                         (BrainFlowPresets.AUXILIARY_PRESET, data_aux)):
        assert data.dtype == np.float64
        assert data.flags.c_contiguous
        np.testing.assert_array_equal(data, latest_by_preset[preset])
        assert board.get_board_data(preset=preset).shape == (data.shape[0], 0)

    board.release_session()
    DataFilter.write_file(data_default, 'default.csv', 'w')
    DataFilter.write_file(data_aux, 'aux.csv', 'w')


if __name__ == "__main__":
    main()
