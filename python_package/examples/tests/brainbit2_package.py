import ctypes
import platform
import struct
from importlib.resources import files

from brainflow.board_shim import BoardIds, BoardShim, BrainFlowInputParams
from brainflow.exit_codes import BrainFlowError, BrainFlowExitCodes


def main():
    lib = files('brainflow').joinpath('lib')
    system = platform.system()
    if system == 'Linux':
        if platform.machine() != 'x86_64' or platform.libc_ver()[0] != 'glibc':
            return
        assert lib.joinpath('libneurosdk2-cxxabi.so').is_file()
        assert lib.joinpath('libneurosdk2.so').is_file()
        params = BrainFlowInputParams()
        params.timeout = 1
        board = BoardShim(BoardIds.BRAINBIT_2_BOARD, params)
        try:
            board.prepare_session()
        except BrainFlowError as error:
            # A runner without a Bluetooth adapter or a headset can still load the SDK.
            if error.exit_code not in (BrainFlowExitCodes.BOARD_NOT_READY_ERROR, BrainFlowExitCodes.SYNC_TIMEOUT_ERROR):
                raise
        else:
            board.release_session()
    else:
        if system == 'Windows':
            bits = struct.calcsize('P') * 8
            filename = f'neurosdk2-x{bits}.dll'
        elif system == 'Darwin':
            filename = 'libneurosdk2.dylib'
        else:
            return
        sdk = ctypes.CDLL(str(lib.joinpath(filename)))
        assert sdk.addSignalCallbackBrainBit2

    assert lib.joinpath('neurosdk2-NOTICES.txt').is_file()


if __name__ == '__main__':
    main()
