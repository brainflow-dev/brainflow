function board_shim_regression()
% Run with regenerated BoardController library and header on the MATLAB path.
    board_id = int32(BoardIds.SYNTHETIC_BOARD);
    preset = int32(BrainFlowPresets.DEFAULT_PRESET);

    % MATLAB indices start from 1, rows in BrainFlow core start from 0
    descr = BoardShim.get_board_descr(board_id, preset);
    gyro_channels = BoardShim.get_gyro_channels(board_id, preset);
    assert(isequal(double(gyro_channels(:)), double(descr.gyro_channels(:)) + 1));

    board_shim = BoardShim(board_id, BrainFlowInputParams());
    assert(~board_shim.is_prepared());
    board_shim.prepare_session();
    cleanup = onCleanup(@() BoardShim.release_all_sessions());
    assert(islogical(board_shim.is_prepared()) && board_shim.is_prepared());

    try
        board_shim.get_board_data(-1, preset);
        message = '';
    catch err
        message = err.message;
    end
    expected = sprintf('Non zero ec: %d', int32(BrainFlowExitCodes.INVALID_ARGUMENTS_ERROR));
    assert(contains(message, expected), 'Unexpected error for negative num_datapoints: "%s"', message);

    board_shim.release_session();
    assert(~board_shim.is_prepared());
    disp('BoardShim regressions passed');
end
