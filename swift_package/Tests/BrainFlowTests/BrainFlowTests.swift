import XCTest
@testable import BrainFlow

final class BrainFlowTests: XCTestCase {
    private func requireNativeLibraries() throws {
        do {
            _ = try BoardShim.get_version()
        } catch {
            throw XCTSkip("BrainFlow native libraries are not available; build BrainFlow into installed/lib or set BRAINFLOW_LIB_DIR.")
        }
    }

    private func assertInvalidArguments<T>(
        _ expression: @autoclosure () throws -> T,
        file: StaticString = #filePath,
        line: UInt = #line
    ) {
        XCTAssertThrowsError(try expression(), file: file, line: line) { error in
            guard let brainFlowError = error as? BrainFlowError else {
                return XCTFail("Expected BrainFlowError, got \(error)", file: file, line: line)
            }
            XCTAssertEqual(
                brainFlowError.exit_code,
                BrainFlowExitCodes.INVALID_ARGUMENTS_ERROR.rawValue,
                file: file,
                line: line
            )
        }
    }

    func testInputParamsJSON() throws {
        var params = BrainFlowInputParams()
        params.serial_port = "/dev/ttyUSB0"
        params.set_master_board(.SYNTHETIC_BOARD)
        let json = try params.to_json()

        XCTAssertTrue(json.contains("serial_port"))
        XCTAssertTrue(json.contains("ttyUSB0"))
        XCTAssertTrue(json.contains("master_board"))
    }

    func testBoardIdsMatchNativeConstants() {
        XCTAssertEqual(BoardIds.SYNCHRONI_NEO_8_CHANNELS_BOARD.rawValue, 61)
        XCTAssertEqual(BoardIds.SHIMMER3_BOARD.rawValue, 68)
        XCTAssertEqual(BoardIds.BRAINBIT_2_BOARD.rawValue, 74)
    }

    func testBoardShimRejectsInvalidArgumentsBeforeNativeCalls() throws {
        let board = try BoardShim(board_id: .SYNTHETIC_BOARD)

        assertInvalidArguments(try board.start_stream(buffer_size: 0))
        assertInvalidArguments(try board.config_board_with_bytes([]))
        assertInvalidArguments(try board.get_current_board_data(num_samples: 0))
    }

    func testDataFilterRejectsInvalidArgumentsBeforeNativeCalls() throws {
        assertInvalidArguments(try DataFilter.perform_wavelet_transform(
            data: [1.0, 2.0], wavelet: .DB3, decomposition_level: Int.max,
            extension_type: .SYMMETRIC))
        assertInvalidArguments(try DataFilter.perform_wavelet_transform(
            data: [1.0, 2.0], wavelet: .DB3, decomposition_level: 101,
            extension_type: .SYMMETRIC))
        assertInvalidArguments(try DataFilter.get_window(
            window_function: .HANNING, window_len: Int.max))
        assertInvalidArguments(try DataFilter.perform_inverse_wavelet_transform(
            wavelet_output: WaveletTransform(coefficients: [0.0, 0.0], decomposition_lengths: [1, 1]),
            original_data_len: Int(CInt.max), wavelet: .HAAR, decomposition_level: 1,
            extension_type: .PERIODIC))
        assertInvalidArguments(try DataFilter.perform_inverse_wavelet_transform(
            wavelet_output: WaveletTransform(coefficients: [0.0], decomposition_lengths: [19, 19, 34]),
            original_data_len: 64, wavelet: WaveletTypes.DB3, decomposition_level: 2, extension_type: WaveletExtensionTypes.SYMMETRIC))
        assertInvalidArguments(try DataFilter.perform_inverse_wavelet_transform(
            wavelet_output: WaveletTransform(coefficients: [0.0], decomposition_lengths: [Int.max]),
            original_data_len: 64, wavelet: WaveletTypes.DB3, decomposition_level: 2, extension_type: WaveletExtensionTypes.SYMMETRIC))
        assertInvalidArguments(try DataFilter.get_csp(data: [[[1.0, 2.0]], [[3.0]]], labels: [0.0, 1.0]))
        assertInvalidArguments(try DataFilter.get_csp(data: [[[1.0, 2.0]]], labels: []))
        assertInvalidArguments(try DataFilter.get_window(window_function: WindowOperations.HANNING.rawValue, window_len: 0))
        assertInvalidArguments(try DataFilter.perform_ifft(data: [Complex(real: 1.0, imag: 0.0)]))
        assertInvalidArguments(try DataFilter.get_psd_welch(data: [1.0, 2.0, 3.0], nfft: 4, overlap: 0, sampling_rate: 250, window: WindowOperations.NO_WINDOW.rawValue))
        assertInvalidArguments(try DataFilter.get_band_power(psd: PSD(ampl: [1.0], freq: []), freq_start: 1.0, freq_end: 2.0))
        assertInvalidArguments(try DataFilter.get_custom_band_powers(
            data: [[1.0, 2.0]],
            bands: [FrequencyBand(start: 1.0, stop: 2.0)],
            channels: [1],
            sampling_rate: 250,
            apply_filter: false
        ))
        assertInvalidArguments(try DataFilter.perform_ica(data: [[1.0, 2.0], [3.0, 4.0]], num_components: 3))
        assertInvalidArguments(try DataFilter.calc_stddev(data: [1.0, 2.0], start_pos: 1, end_pos: 3))
        assertInvalidArguments(try DataFilter.get_railed_percentage(data: [], gain: 24))
        assertInvalidArguments(try DataFilter.get_oxygen_level(ppg_ir: [1.0], ppg_red: [1.0, 2.0], sampling_rate: 25))
        assertInvalidArguments(try DataFilter.get_heart_rate(ppg_ir: [1.0, 2.0], ppg_red: [1.0, 2.0], sampling_rate: 25, fft_size: 1023))
    }

    func testDataFilterRejectsOutOfRangeNativeIntegers() throws {
        try requireNativeLibraries()
        var data = [1.0, 2.0, 3.0, 4.0]
        assertInvalidArguments(try DataFilter.perform_lowpass(
            data: &data, sampling_rate: Int.max, cutoff: 20.0, order: 4,
            filter_type: .BUTTERWORTH, ripple: 0.0))
        assertInvalidArguments(try DataFilter.perform_rolling_filter(
            data: &data, period: Int.max, operation: .MEAN))
        assertInvalidArguments(try DataFilter.get_nearest_power_of_two(Int.max))
        assertInvalidArguments(try DataFilter.get_psd(
            data: data, sampling_rate: Int.max, window: .NO_WINDOW))
        XCTAssertEqual(data, [1.0, 2.0, 3.0, 4.0])
    }

    func testBrainFlowGetDataSyntheticBoard() throws {
        try requireNativeLibraries()
        let board = try BoardShim(board_id: .SYNTHETIC_BOARD)
        try board.prepare_session()
        XCTAssertTrue(try board.is_prepared())

        try board.start_stream(buffer_size: 45000)
        Thread.sleep(forTimeInterval: 1.0)
        XCTAssertGreaterThan(try board.get_board_data_count(), 0)

        let currentData = try board.get_current_board_data(num_samples: 16)
        XCTAssertEqual(currentData.count, try BoardShim.get_num_rows(board_id: BoardIds.SYNTHETIC_BOARD.rawValue))
        XCTAssertLessThanOrEqual(currentData.first?.count ?? 0, 16)

        try board.stop_stream()
        let data = try board.get_board_data()
        try board.release_session()

        XCTAssertEqual(data.count, try BoardShim.get_num_rows(board_id: BoardIds.SYNTHETIC_BOARD.rawValue))
        XCTAssertGreaterThan(data.first?.count ?? 0, 0)
    }

    func testMarkersSyntheticBoard() throws {
        try requireNativeLibraries()
        let board = try BoardShim(board_id: .SYNTHETIC_BOARD)
        try board.prepare_session()
        try board.start_stream(buffer_size: 45000)
        try board.insert_marker(1.0)
        Thread.sleep(forTimeInterval: 0.5)
        try board.stop_stream()
        let data = try board.get_board_data()
        try board.release_session()

        let markerChannel = try BoardShim.get_marker_channel(board_id: BoardIds.SYNTHETIC_BOARD.rawValue)
        XCTAssertTrue(data[markerChannel].contains { abs($0 - 1.0) < 0.0001 })
    }

    func testReadWriteFile() throws {
        try requireNativeLibraries()
        let data = [
            [1.0, 2.0, 3.0],
            [4.0, 5.0, 6.0]
        ]
        let fileName = NSTemporaryDirectory() + "/brainflow_swift_read_write.csv"
        try DataFilter.write_file(data: data, file_name: fileName, file_mode: "w")
        let restored = try DataFilter.read_file(fileName)

        XCTAssertEqual(restored.count, data.count)
        XCTAssertEqual(restored.first?.count, data.first?.count)
    }

    func testDownsamplingAndTransforms() throws {
        try requireNativeLibraries()
        let data = Array(0..<128).map(Double.init)
        let downsampled = try DataFilter.perform_downsampling(data: data, period: 4, operation: .MEAN)
        XCTAssertEqual(downsampled.count, 32)

        let fft = try DataFilter.perform_fft(data: data, start_pos: 0, end_pos: 128, window: .NO_WINDOW)
        XCTAssertEqual(fft.count, 65)

        let restored = try DataFilter.perform_ifft(data: fft)
        XCTAssertEqual(restored.count, 128)
    }

    func testSignalFilteringDenoisingAndBandPower() throws {
        try requireNativeLibraries()
        var data = (0..<256).map { index in sin(Double(index) / 10.0) }
        try DataFilter.perform_lowpass(data: &data, sampling_rate: 250, cutoff: 30.0, order: 4, filter_type: .BUTTERWORTH, ripple: 0.0)
        try DataFilter.perform_highpass(data: &data, sampling_rate: 250, cutoff: 1.0, order: 4, filter_type: .BUTTERWORTH, ripple: 0.0)
        try DataFilter.perform_wavelet_denoising(
            data: &data,
            wavelet: .DB5,
            decomposition_level: 3,
            wavelet_denoising: .SURESHRINK,
            threshold: .HARD,
            extension_type: .SYMMETRIC,
            noise_level: .FIRST_LEVEL
        )

        let psd = try DataFilter.get_psd(data: data, start_pos: 0, end_pos: data.count, sampling_rate: 250, window: WindowOperations.HANNING.rawValue)
        let power = try DataFilter.get_band_power(psd: psd, freq_start: 4.0, freq_end: 30.0)
        XCTAssertTrue(power.isFinite)
    }

    func testSignalQuality() throws {
        try requireNativeLibraries()
        let samples = 1024
        let rate = 128
        let time = (0..<samples).map { Double($0) / Double(rate) }
        var contaminated = [Double](repeating: 0, count: samples)
        contaminated[0] = .nan
        contaminated[1] = 100
        contaminated[2] = -100
        let data = [time.map { sin(2 * .pi * 10 * $0) }, contaminated,
                    time.map { 2 * sin(2 * .pi * 20 * $0) }]
        let channels = [2, 1, 0]
        var options = SignalQualityOptions(enable_clipping: true, lower_bound: -10, upper_bound: 10,
                                           min_channels: 2)
        let quality = try DataFilter.get_signal_quality(data: data, channels: channels,
                                                        sampling_rate: rate, options: options)
        let report = quality.quality[1]
        XCTAssertEqual(report.channel, 1)
        XCTAssertEqual(report.flags, [.nonfinite, .clipped, .flatline])
        XCTAssertEqual(report.nonfinite_percentage, 100.0 / Double(samples))
        XCTAssertEqual(report.clipped_percentage, 200.0 / Double(samples))
        XCTAssertEqual(report.longest_flatline_seconds, Double(samples - 4) / Double(rate))
        let result = try DataFilter.get_avg_band_powers_with_quality(
            data: data, channels: channels, sampling_rate: rate, apply_filter: false, options: options)
        let expected = try DataFilter.get_avg_band_powers(
            data: data, channels: [2, 0], sampling_rate: rate, apply_filter: false)
        XCTAssertTrue(result.valid)
        XCTAssertEqual(result.signal_quality, quality)
        XCTAssertEqual(quality.used_channels, [2, 0])
        XCTAssertEqual(quality.rejected_channels, [1])
        XCTAssertEqual(result.avg_band_powers, expected.average)
        XCTAssertEqual(result.stddev_band_powers, expected.stddev)
        options.min_channels = 3
        let invalid = try DataFilter.get_avg_band_powers_with_quality(
            data: data, channels: channels, sampling_rate: rate, apply_filter: false, options: options)
        XCTAssertFalse(invalid.valid)
        XCTAssertEqual(invalid.reason, .insufficientChannels)
        XCTAssertNil(invalid.avg_band_powers)
        XCTAssertNil(invalid.stddev_band_powers)
        assertInvalidArguments(try DataFilter.get_signal_quality(data: data, channels: [0, 0], sampling_rate: rate))
    }

    func testICA() throws {
        try requireNativeLibraries()
        let rows = 4
        let cols = 128
        let data = (0..<rows).map { row in
            (0..<cols).map { col in sin(Double(col + row) / 8.0) + Double(row) }
        }
        let ica = try DataFilter.perform_ica(data: data, num_components: 2)

        XCTAssertEqual(ica.w.count, 2)
        XCTAssertEqual(ica.k.count, 2)
        XCTAssertEqual(ica.a.count, rows)
        XCTAssertEqual(ica.s.count, 2)
    }

    func testMLModelPrediction() throws {
        try requireNativeLibraries()
        let params = BrainFlowModelParams(metric: .MINDFULNESS, classifier: .DEFAULT_CLASSIFIER)
        let model = try MLModel(params: params)

        try model.prepare()
        let prediction = try model.predict(input_data: [0.2, 0.3, 0.4, 0.5, 0.6])
        try model.release()

        XCTAssertFalse(prediction.isEmpty)
        XCTAssertTrue(prediction.allSatisfy(\.isFinite))
    }
}
