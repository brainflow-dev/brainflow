import argparse
import time

from brainflow.board_shim import BoardShim, BrainFlowInputParams, BoardIds


def main():
    BoardShim.enable_dev_board_logger()

    parser = argparse.ArgumentParser()
    parser.add_argument('--board-id', type=int, default=BoardIds.BRAINBIT_BOARD,
                        choices=[BoardIds.BRAINBIT_BOARD, BoardIds.BRAINBIT_2_BOARD])
    parser.add_argument('--serial-number', default='')
    args = parser.parse_args()

    params = BrainFlowInputParams()
    params.serial_number = args.serial_number
    board = BoardShim(args.board_id, params)
    board.prepare_session()

    board.start_stream(45000, 'file://raw_data.csv:w')
    # its a little tricky and unclear, need to call start_stream to create data acquisition thread(it also sends CommandStartSignal)
    # after that send CommandStartResist, CommandStopResist and to get EEG data call CommandStartSignal manually
    board.config_board('CommandStartResist')
    time.sleep(5)
    board.config_board('CommandStopResist')
    board.config_board('CommandStartSignal')
    time.sleep(5)
    data = board.get_board_data()
    board.stop_stream()
    board.release_session()

    print(data)


if __name__ == "__main__":
    main()
