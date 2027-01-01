import koffi from 'koffi';
import _ from 'lodash';
import os from 'os';

import {
    AggOperations,
    BrainFlowError,
    BrainFlowExitCodes,
    DetrendOperations,
    FilterTypes,
    LogLevels,
    NoiseEstimationLevelTypes,
    NoiseTypes,
    ThresholdTypes,
    WaveletDenoisingTypes,
    WaveletExtensionTypes,
    WaveletTypes,
    WindowOperations
} from './brainflow.types';
import {complex} from './complex';
import {DataHandlerCLikeFunctions as CLike, DataHandlerFunctions} from './functions.types';
import {resolveLibPath} from './lib_path';

export enum SignalQualityFlags
{
    GOOD = 0,
    NONFINITE = 1,
    CLIPPED = 2,
    FLATLINE = 4
}

export interface SignalQualityOptions
{
    clippingBounds?: readonly [number, number] | null;
    maxClippedPercentage?: number;
    flatlineTolerance?: number;
    maxFlatlineSeconds?: number;
    minChannels?: number;
}

export interface ChannelQuality
{
    channel: number;
    flags: SignalQualityFlags;
    nonfinitePercentage: number;
    clippedPercentage: number;
    flatlinePercentage: number;
    longestFlatlineSeconds: number;
}

export interface SignalQualityResult
{
    channels: number[];
    quality: ChannelQuality[];
    usedChannels: number[];
    rejectedChannels: number[];
    qualityPolicy: Required<SignalQualityOptions>;
}

export interface BandPowerQualityResult extends SignalQualityResult
{
    valid: boolean;
    reason: 'ok' | 'insufficient_channels' | 'no_band_power';
    avgBandPowers: number[] | null;
    stddevBandPowers: number[] | null;
}

const standardBands = [[2, 4], [4, 8], [8, 13], [13, 30], [30, 45]];

class DataHandlerDLL extends DataHandlerFunctions
{

    private static instance: DataHandlerDLL;

    private libPath: string;
    private dllPath: string;
    private lib: koffi.IKoffiLib;

    private constructor()
    {
        super ();
        this.libPath = resolveLibPath();
        this.dllPath = this.getDLLPath();
        this.lib = this.getLib();

        this.getRailedPercentage = this.lib.func(CLike.get_railed_percentage);
        this.performLowPass = this.lib.func(CLike.perform_lowpass);
        this.performHighPass = this.lib.func(CLike.perform_highpass);
        this.performBandPass = this.lib.func(CLike.perform_bandpass);
        this.performBandStop = this.lib.func(CLike.perform_bandstop);
        this.removeEnvironmentalNoise = this.lib.func(CLike.remove_environmental_noise);
        this.writeFile = this.lib.func(CLike.write_file);
        this.readFile = this.lib.func(CLike.read_file);
        this.getNumElementsInFile = this.lib.func(CLike.get_num_elements_in_file);
        this.performDownsampling = this.lib.func(CLike.perform_downsampling);
        this.performRollingFilter = this.lib.func(CLike.perform_rolling_filter);
        this.performWaveletTransform = this.lib.func(CLike.perform_wavelet_transform);
        this.performInverseWaveletTransformChecked =
            this.lib.func(CLike.perform_inverse_wavelet_transform_checked);
        this.performWaveletDenoising = this.lib.func(CLike.perform_wavelet_denoising);
        this.getWindow = this.lib.func(CLike.get_window);
        this.performFft = this.lib.func(CLike.perform_fft);
        this.performIfft = this.lib.func(CLike.perform_ifft);
        this.getNearestPowerOfTwo = this.lib.func(CLike.get_nearest_power_of_two);
        this.getPsd = this.lib.func(CLike.get_psd);
        this.getPsdWelch = this.lib.func(CLike.get_psd_welch);
        this.getBandPower = this.lib.func(CLike.get_band_power);
        this.getCustomBandPowers = this.lib.func(CLike.get_custom_band_powers);
        this.getSignalQuality = this.lib.func(CLike.get_signal_quality_flat);
        this.getCustomBandPowersWithQuality = this.lib.func(CLike.get_custom_band_powers_with_quality_flat);
        this.getOxygenLevel = this.lib.func(CLike.get_oxygen_level);
        this.getHeartRate = this.lib.func(CLike.get_heart_rate);
        this.restoreDataFromWaveletDetailedCoeffs =
            this.lib.func(CLike.restore_data_from_wavelet_detailed_coeffs);
        this.detectPeaksZScore = this.lib.func(CLike.detect_peaks_z_score);
        this.performIca = this.lib.func(CLike.perform_ica);
        this.getActivityIndex = this.lib.func(CLike.get_activity_index);
        this.rereferenceChannels = this.lib.func(CLike.rereference_channels);
        this.getCsp = this.lib.func(CLike.get_csp);
        this.detrend = this.lib.func(CLike.detrend);
        this.calcStddev = this.lib.func(CLike.calc_stddev);
        this.setLogLevelDataHandler = this.lib.func(CLike.set_log_level_data_handler);
        this.setLogFileDataHandler = this.lib.func(CLike.set_log_file_data_handler);
        this.logMessageDataHandler = this.lib.func(CLike.log_message_data_handler);
        this.getVersionDataHandler = this.lib.func(CLike.get_version_data_handler);
    }

    private getDLLPath()
    {
        const platform = os.platform();
        const arch = os.arch();
        switch (platform)
        {
            case 'darwin':
                return `${this.libPath}/libDataHandler.dylib`;
            case 'win32':
                return arch === 'x64' ? `${this.libPath}/DataHandler.dll` :
                                        `${this.libPath}/DataHandler32.dll`;
            case 'linux':
                return `${this.libPath}/libDataHandler.so`;
            default:
                throw new BrainFlowError (
                    BrainFlowExitCodes.GENERAL_ERROR, `OS ${platform} is not supported.`);
        }
    }

    private getLib()
    {
        try
        {
            const lib = koffi.load(this.dllPath);
            return lib;
        }
        catch (err)
        {
            console.error(err);
            throw new BrainFlowError (BrainFlowExitCodes.GENERAL_ERROR,
                `${'Could not load DataHandlerDLL DLL - path://'}${this.dllPath}`);
        }
    }

    public static getInstance(): DataHandlerDLL
    {
        if (!DataHandlerDLL.instance)
        {
            DataHandlerDLL.instance = new DataHandlerDLL ();
        }
        return DataHandlerDLL.instance;
    }
}

export class DataFilter
{
    private static checkMatrix(data: number[][], requireFinite = false): number
    {
        if (!Array.isArray(data) || data.length === 0 || !Array.isArray(data[0]) || data[0].length === 0)
        {
            throw new BrainFlowError (BrainFlowExitCodes.INVALID_ARGUMENTS_ERROR, 'Input matrix must be non-empty');
        }
        const columns = data[0].length;
        if (data.length * columns > 2147483647)
        {
            throw new BrainFlowError (BrainFlowExitCodes.INVALID_ARGUMENTS_ERROR, 'Input matrix must be rectangular and fit native dimensions');
        }
        // Value iteration also rejects sparse arrays, whose holes flat() would omit.
        for (const row of data)
        {
            if (!Array.isArray(row) || row.length !== columns)
            {
                throw new BrainFlowError (BrainFlowExitCodes.INVALID_ARGUMENTS_ERROR, 'Input matrix must be rectangular');
            }
            if (requireFinite)
            {
                for (const value of row)
                {
                    if (!Number.isFinite(value))
                    {
                        throw new BrainFlowError (BrainFlowExitCodes.INVALID_ARGUMENTS_ERROR, 'Input matrix must contain finite numbers');
                    }
                }
            }
        }
        return columns;
    }

    private static checkChannels(data: number[][], channels: number[], columns: number,
        allowNonfinite = false): void
    {
        if (!Array.isArray(channels) || channels.length === 0 || channels.length * columns > 2147483647)
        {
            throw new BrainFlowError (BrainFlowExitCodes.INVALID_ARGUMENTS_ERROR, 'Invalid channel selection');
        }
        for (const channel of channels)
        {
            if (!Number.isInteger(channel) || channel < 0 || channel >= data.length)
            {
                throw new BrainFlowError (BrainFlowExitCodes.INVALID_ARGUMENTS_ERROR, 'Invalid channel selection');
            }
            for (const value of data[channel])
            {
                if (typeof value !== 'number' || (!allowNonfinite && !Number.isFinite(value)))
                {
                    throw new BrainFlowError (BrainFlowExitCodes.INVALID_ARGUMENTS_ERROR,
                        allowNonfinite ? 'Selected channels must contain numbers' :
                            'Selected channels must contain finite numbers');
                }
            }
        }
    }

    private static checkBands(bands: number[][]): void
    {
        if (!Array.isArray(bands) || bands.length === 0 || bands.length > 2147483647)
        {
            throw new BrainFlowError (BrainFlowExitCodes.INVALID_ARGUMENTS_ERROR, 'Bands must contain finite start/stop pairs');
        }
        for (const band of bands)
        {
            if (!Array.isArray(band) || band.length !== 2 || !Number.isFinite(band[0]) || !Number.isFinite(band[1]))
            {
                throw new BrainFlowError (BrainFlowExitCodes.INVALID_ARGUMENTS_ERROR, 'Bands must contain finite start/stop pairs');
            }
        }
    }

    private static qualityInput(data: number[][], channels: number[], samplingRate: number,
        options: SignalQualityOptions)
    {
        const columns = DataFilter.checkMatrix(data);
        DataFilter.checkChannels(data, channels, columns, true);
        if (columns < 2 || new Set(channels).size !== channels.length ||
            channels.length * 4 > 2147483647 || !Number.isInteger(samplingRate) ||
            samplingRate < 1 || samplingRate > 2147483647 || !options || typeof options !== 'object')
        {
            throw new BrainFlowError (BrainFlowExitCodes.INVALID_ARGUMENTS_ERROR, 'Invalid signal quality input');
        }
        const {clippingBounds = null, maxClippedPercentage = 0, flatlineTolerance = 0,
            maxFlatlineSeconds = 0.5, minChannels = 1} = options;
        if ((clippingBounds !== null && (!Array.isArray(clippingBounds) || clippingBounds.length !== 2 ||
                !Number.isFinite(clippingBounds[0]) || !Number.isFinite(clippingBounds[1]))) ||
            ![maxClippedPercentage, flatlineTolerance, maxFlatlineSeconds].every(Number.isFinite) ||
            !Number.isInteger(minChannels) || minChannels < 1 || minChannels > 2147483647)
        {
            throw new BrainFlowError (BrainFlowExitCodes.INVALID_ARGUMENTS_ERROR, 'Invalid signal quality policy');
        }
        const bounds = clippingBounds === null ? null : [clippingBounds[0], clippingBounds[1]] as const;
        return {
            columns,
            selected: channels.flatMap(channel => data[channel]),
            flags: new Array<number>(channels.length).fill(0),
            measurements: new Array<number>(channels.length * 4).fill(0),
            policy: {clippingBounds: bounds, maxClippedPercentage, flatlineTolerance,
                maxFlatlineSeconds, minChannels},
            nativeOptions: [Number(bounds !== null), bounds?.[0] ?? 0, bounds?.[1] ?? 0,
                maxClippedPercentage, flatlineTolerance, maxFlatlineSeconds, minChannels] as const
        };
    }

    private static qualityResult(channels: number[], flags: number[], measurements: number[],
        qualityPolicy: Required<SignalQualityOptions>): SignalQualityResult
    {
        const quality = channels.map((channel, row) => ({
            channel,
            flags: flags[row],
            nonfinitePercentage: measurements[4 * row],
            clippedPercentage: measurements[4 * row + 1],
            flatlinePercentage: measurements[4 * row + 2],
            longestFlatlineSeconds: measurements[4 * row + 3]
        }));
        return {channels: channels.slice(), quality, qualityPolicy,
            usedChannels: channels.filter((_, row) => flags[row] === SignalQualityFlags.GOOD),
            rejectedChannels: channels.filter((_, row) => flags[row] !== SignalQualityFlags.GOOD)};
    }

    private static checkPairedArrays(first: number[], second: number[]): void
    {
        if (!Array.isArray(first) || !Array.isArray(second) || first.length !== second.length)
        {
            throw new BrainFlowError (BrainFlowExitCodes.INVALID_ARGUMENTS_ERROR,
                'Input array lengths must match');
        }
    }

    // logging methods
    public static setLogLevel(logLevel: LogLevels): void
    {
        const res = DataHandlerDLL.getInstance().setLogLevelDataHandler(logLevel);
        if (res !== BrainFlowExitCodes.STATUS_OK)
        {
            throw new BrainFlowError (res, 'Could not set log level properly');
        }
    }

    public static setLogFile(file: string): void
    {
        const res = DataHandlerDLL.getInstance().setLogFileDataHandler(file);
        if (res !== BrainFlowExitCodes.STATUS_OK)
        {
            throw new BrainFlowError (res, 'Could not redirect to log file');
        }
    }

    public static logMessage(logLevel: LogLevels, message: string): void
    {
        const res = DataHandlerDLL.getInstance().logMessageDataHandler(logLevel, message);
        if (res !== BrainFlowExitCodes.STATUS_OK)
        {
            throw new BrainFlowError (res, 'Could not writte message');
        }
    }

    public static getVersion(): string
    {
        const len = [0];
        let out = ['\0'.repeat(512)];
        const res = DataHandlerDLL.getInstance().getVersionDataHandler(out, len, 512);
        if (res !== BrainFlowExitCodes.STATUS_OK)
        {
            throw new BrainFlowError (res, 'Could not get version info');
        }
        return out[0].substring(0, len[0]);
    }

    // signal processing methods
    public static getRailedPercentage(data: number[], gain: number): number
    {
        const output = [0];
        const res =
            DataHandlerDLL.getInstance().getRailedPercentage(data, data.length, gain, output);
        if (res !== BrainFlowExitCodes.STATUS_OK)
        {
            throw new BrainFlowError (res, 'Could not get railed percentage');
        }
        return output[0];
    }

    public static performLowPass(data: number[], samplingRate: number, cutoff: number,
        order: number, filterType: FilterTypes, ripple: number)
    {
        const res = DataHandlerDLL.getInstance().performLowPass(
            data, data.length, samplingRate, cutoff, order, filterType, ripple);
        if (res !== BrainFlowExitCodes.STATUS_OK)
        {
            throw new BrainFlowError (res, 'Could not apply filter');
        }
    }

    public static performHighPass(data: number[], samplingRate: number, cutoff: number,
        order: number, filterType: FilterTypes, ripple: number)
    {
        const res = DataHandlerDLL.getInstance().performHighPass(
            data, data.length, samplingRate, cutoff, order, filterType, ripple);
        if (res !== BrainFlowExitCodes.STATUS_OK)
        {
            throw new BrainFlowError (res, 'Could not apply filter');
        }
    }

    public static performBandPass(data: number[], samplingRate: number, startFreq: number,
        stopFreq: number, order: number, filterType: FilterTypes, ripple: number)
    {
        const res = DataHandlerDLL.getInstance().performBandPass(
            data, data.length, samplingRate, startFreq, stopFreq, order, filterType, ripple);
        if (res !== BrainFlowExitCodes.STATUS_OK)
        {
            throw new BrainFlowError (res, 'Could not apply filter');
        }
    }

    public static performBandStop(data: number[], samplingRate: number, startFreq: number,
        stopFreq: number, order: number, filterType: FilterTypes, ripple: number)
    {
        const res = DataHandlerDLL.getInstance().performBandStop(
            data, data.length, samplingRate, startFreq, stopFreq, order, filterType, ripple);
        if (res !== BrainFlowExitCodes.STATUS_OK)
        {
            throw new BrainFlowError (res, 'Could not apply filter');
        }
    }

    public static removeEnvironmentalNoise(
        data: number[], samplingRate: number, noiseType: NoiseTypes)
    {
        const res = DataHandlerDLL.getInstance().removeEnvironmentalNoise(
            data, data.length, samplingRate, noiseType);
        if (res !== BrainFlowExitCodes.STATUS_OK)
        {
            throw new BrainFlowError (res, 'Could not apply filter');
        }
    }

    public static writeFile(data: number[][], file: string, mode: string)
    {
        const columns = DataFilter.checkMatrix(data, true);
        const flat = data.flat();
        const res =
            DataHandlerDLL.getInstance().writeFile(flat, data.length, columns, file, mode);
        if (res !== BrainFlowExitCodes.STATUS_OK)
        {
            throw new BrainFlowError (res, 'Could not write file');
        }
    }

    public static readFile(file: string): number[][]
    {
        const numElems = DataFilter.getNumElementsInFile(file);
        const dataArr = [...new Array (numElems).fill(0)];
        const rows = [0];
        const cols = [0];
        const res = DataHandlerDLL.getInstance().readFile(dataArr, rows, cols, file, numElems);
        if (res !== BrainFlowExitCodes.STATUS_OK)
        {
            throw new BrainFlowError (res, 'Could not read file');
        }
        return _.chunk(dataArr, cols[0]);
    }

    private static getNumElementsInFile(file: string): number
    {
        const output = [0];
        const res = DataHandlerDLL.getInstance().getNumElementsInFile(file, output);
        if (res !== BrainFlowExitCodes.STATUS_OK)
        {
            throw new BrainFlowError (res, 'Could not get info about file');
        }
        return output[0];
    }

    public static performDownsampling(
        data: number[], period: number, aggOperation: AggOperations): number[]
    {
        if (period < 1)
        {
            throw new BrainFlowError (BrainFlowExitCodes.INVALID_ARGUMENTS_ERROR, 'invalid period');
        }
        const len = Math.trunc(data.length / period)
        const output = [...new Array (len).fill(0)];
        const res = DataHandlerDLL.getInstance().performDownsampling(
            data, data.length, period, aggOperation, output);
        if (res !== BrainFlowExitCodes.STATUS_OK)
        {
            throw new BrainFlowError (res, 'Could not perform downsampling');
        }
        return output;
    }

    public static performRollingFilter(
        data: number[], period: number, aggOperation: AggOperations)
    {
        if (!Number.isInteger(period) || period < 1)
        {
            throw new BrainFlowError (BrainFlowExitCodes.INVALID_ARGUMENTS_ERROR, 'invalid period');
        }
        const res = DataHandlerDLL.getInstance().performRollingFilter(
            data, data.length, period, aggOperation);
        if (res !== BrainFlowExitCodes.STATUS_OK)
        {
            throw new BrainFlowError (res, 'Could not apply filter');
        }
    }

    public static performWaveletDenoising(data: number[], wavelet: WaveletTypes,
        decompositionLevel: number, waveletDenoising = WaveletDenoisingTypes.SURESHRINK,
        threshold = ThresholdTypes.HARD, extensionType = WaveletExtensionTypes.SYMMETRIC,
        noiseLevel = NoiseEstimationLevelTypes.FIRST_LEVEL)
    {
        const res = DataHandlerDLL.getInstance().performWaveletDenoising(data, data.length, wavelet,
            decompositionLevel, waveletDenoising, threshold, extensionType, noiseLevel);
        if (res !== BrainFlowExitCodes.STATUS_OK)
        {
            throw new BrainFlowError (res, 'Could not perform denosing');
        }
    }

    public static getOxygenLevel(ppgIr: number[], ppgRed: number[], samplingRate: number,
        coef1 = 1.5958422, coef2 = -34.6596622, coef3 = 112.6898759): number
    {
        this.checkPairedArrays(ppgIr, ppgRed);
        const output = [0];
        const res = DataHandlerDLL.getInstance().getOxygenLevel(
            ppgIr, ppgRed, ppgIr.length, samplingRate, coef1, coef2, coef3, output);
        if (res !== BrainFlowExitCodes.STATUS_OK)
        {
            throw new BrainFlowError (res, 'Could not calculate oxygen level');
        }
        return output[0];
    }

    public static getHeartRate(
        ppgIr: number[], ppgRed: number[], samplingRate: number, fftSize: number): number
    {
        this.checkPairedArrays(ppgIr, ppgRed);
        const output = [0];
        const res = DataHandlerDLL.getInstance().getHeartRate(
            ppgIr, ppgRed, ppgIr.length, samplingRate, fftSize, output);
        if (res !== BrainFlowExitCodes.STATUS_OK)
        {
            throw new BrainFlowError (res, 'Could not calculate heartrate');
        }
        return output[0];
    }

    /**
     * Return normalized channel-mean band powers and coefficients of variation (population
     * stddev / mean of absolute channel powers). Zero-power bands have zero variation;
     * an all-zero total returns zero normalized powers.
     * Filtering demeans and applies padded, initialized zero-phase 48-52 and 58-62 Hz
     * notches only when their upper edges are below 90% of Nyquist. There is no automatic
     * passband, so preprocessing is independent of the requested integration bands.
     * Margins estimated from the complete cascade impulse-response tail are discarded at
     * both ends; this estimate is not a guaranteed artifact bound. Supply surrounding
     * samples and account for the resulting delay in live analysis. Without filtering
     * there is no preprocessing or trimming. At least max(8, 2 * getNearestPowerOfTwo(samplingRate))
     * samples must remain. Data and edges must be finite; bands require
     * 0 <= start < stop <= Nyquist. Mains notches also attenuate overlapping bands.
     */
    public static getCustomBandPowers(data: number[][], bands: number[][], channels: number[],
        samplingRate: number, applyFilters = true): [number[], number[]]
    {
        const columns = DataFilter.checkMatrix(data);
        DataFilter.checkChannels(data, channels, columns);
        DataFilter.checkBands(bands);
        var i: number;
        var j: number;
        const avgBands = [...new Array (bands.length).fill(0)];
        const stddevBands = [...new Array (bands.length).fill(0)];
        const data1D = [...new Array (columns * channels.length).fill(0)];
        const startFreqs = [...new Array (bands.length).fill(0)];
        const stopFreqs = [...new Array (bands.length).fill(0)];
        for (i = 0; i < bands.length; i++)
        {
            startFreqs[i] = bands[i][0]
            stopFreqs[i] = bands[i][1]
        }
        for (i = 0; i < channels.length; i++)
        {
            for (j = 0; j < columns; j++)
            {
                data1D[j + columns * i] = data[channels[i]][j];
            }
        }
        const res = DataHandlerDLL.getInstance().getCustomBandPowers(data1D, channels.length,
            columns, startFreqs, stopFreqs, bands.length, samplingRate,
            Number (applyFilters), avgBands, stddevBands);
        if (res !== BrainFlowExitCodes.STATUS_OK)
        {
            throw new BrainFlowError (res, 'Could not calculate band powers');
        }
        return [avgBands, stddevBands];
    }

    /**
     * Calculate normalized mean powers for bands 2-4, 4-8, 8-13, 13-30, 30-45 Hz.
     * Uses getCustomBandPowers preprocessing, minimum retained length, and variation semantics.
     */
    public static getAvgBandPowers(data: number[][], channels: number[], samplingRate: number,
        applyFilters = true): [number[], number[]]
    {
        return DataFilter.getCustomBandPowers(data, standardBands, channels, samplingRate, applyFilters);
    }

    /** Inspect unique raw channels and return per-channel flags and measurements. */
    public static getSignalQuality(data: number[][], channels: number[], samplingRate: number,
        options: SignalQualityOptions = {}): SignalQualityResult
    {
        const input = DataFilter.qualityInput(data, channels, samplingRate, options);
        const res = DataHandlerDLL.getInstance().getSignalQuality(input.selected, channels.length,
            input.columns, samplingRate, ...input.nativeOptions, input.flags, input.measurements);
        if (res !== BrainFlowExitCodes.STATUS_OK)
        {
            throw new BrainFlowError (res, 'Could not calculate signal quality');
        }
        return DataFilter.qualityResult(channels, input.flags, input.measurements, input.policy);
    }

    /** Calculate powers over whole accepted channels. Invalid results have null powers. */
    public static getCustomBandPowersWithQuality(data: number[][], bands: number[][], channels: number[],
        samplingRate: number, applyFilters = true, options: SignalQualityOptions = {}): BandPowerQualityResult
    {
        DataFilter.checkBands(bands);
        const input = DataFilter.qualityInput(data, channels, samplingRate, options);
        if (typeof applyFilters !== 'boolean' || bands.length * channels.length > 2147483647)
        {
            throw new BrainFlowError (BrainFlowExitCodes.INVALID_ARGUMENTS_ERROR, 'Invalid band-power input');
        }
        const starts = bands.map(band => band[0]);
        const stops = bands.map(band => band[1]);
        const avg = new Array<number>(bands.length).fill(0);
        const stddev = new Array<number>(bands.length).fill(0);
        const nativeValid = [0];
        const res = DataHandlerDLL.getInstance().getCustomBandPowersWithQuality(input.selected,
            channels.length, input.columns, starts, stops, bands.length, samplingRate, Number(applyFilters),
            ...input.nativeOptions, avg, stddev, input.flags, input.measurements, nativeValid);
        if (res !== BrainFlowExitCodes.STATUS_OK)
        {
            throw new BrainFlowError (res, 'Could not calculate quality-aware band powers');
        }
        const quality = DataFilter.qualityResult(channels, input.flags, input.measurements, input.policy);
        const valid = nativeValid[0] !== 0;
        const reason = valid ? 'ok' :
            quality.usedChannels.length < input.policy.minChannels ? 'insufficient_channels' : 'no_band_power';
        return {...quality, valid, reason, avgBandPowers: valid ? avg : null, stddevBandPowers: valid ? stddev : null};
    }

    /** Calculate the five standard bands over whole accepted channels. */
    public static getAvgBandPowersWithQuality(data: number[][], channels: number[], samplingRate: number,
        applyFilters = true, options: SignalQualityOptions = {}): BandPowerQualityResult
    {
        return DataFilter.getCustomBandPowersWithQuality(data, standardBands, channels, samplingRate,
            applyFilters, options);
    }

    public static getNearestPowerOfTwo(value: number): number
    {
        const output = [0];
        const res = DataHandlerDLL.getInstance().getNearestPowerOfTwo(value, output);
        if (res !== BrainFlowExitCodes.STATUS_OK)
        {
            throw new BrainFlowError (res, 'Could not get nearest power');
        }
        return output[0];
    }

    public static getWindow(windowFunction: WindowOperations, len: number): number[]
    {
        const output = [...new Array (len).fill(0)];
        const res = DataHandlerDLL.getInstance().getWindow(windowFunction, len, output);
        if (res !== BrainFlowExitCodes.STATUS_OK)
        {
            throw new BrainFlowError (res, 'Could not get window');
        }
        return output;
    }

    public static performFft(data: number[], windowType: WindowOperations): complex[]
    {
        var i: number;
        if (data.length % 2 != 0)
        {
            throw new BrainFlowError (
                BrainFlowExitCodes.INVALID_ARGUMENTS_ERROR, "invalid input length");
        }
        const outputLen = Math.trunc(data.length / 2 + 1);
        const outputRe = [...new Array (outputLen).fill(0)];
        const outputIm = [...new Array (outputLen).fill(0)];
        const res = DataHandlerDLL.getInstance().performFft(
            data, data.length, windowType, outputRe, outputIm);
        if (res !== BrainFlowExitCodes.STATUS_OK)
        {
            throw new BrainFlowError (res, 'Could not calc fft');
        }
        const output: complex[] = [];
        for (i = 0; i < outputLen; i++)
        {
            output.push(new complex (outputRe[i], outputIm[i]));
        }
        return output;
    }

    public static performIfft(data: complex[]): number[]
    {
        var i: number;
        const output = [...new Array (2 * (data.length - 1)).fill(0)];
        const tempRe = [...new Array (data.length).fill(0)];
        const tempIm = [...new Array (data.length).fill(0)];
        for (i = 0; i < data.length; i++)
        {
            tempRe[i] = data[i].real;
            tempIm[i] = data[i].img;
        }
        const res = DataHandlerDLL.getInstance().performIfft(tempRe, tempIm, output.length, output);
        if (res !== BrainFlowExitCodes.STATUS_OK)
        {
            throw new BrainFlowError (res, 'Could not calc ifft');
        }

        return output;
    }

    public static getPsd(
        data: number[], samplingRate: number, windowType: WindowOperations): [number[], number[]]
    {
        if (data.length % 2 != 0)
        {
            throw new BrainFlowError (
                BrainFlowExitCodes.INVALID_ARGUMENTS_ERROR, "invalid input length");
        }
        const outputLen = Math.trunc(data.length / 2 + 1);
        const ampls = [...new Array (outputLen).fill(0)];
        const freqs = [...new Array (outputLen).fill(0)];
        const res = DataHandlerDLL.getInstance().getPsd(
            data, data.length, samplingRate, windowType, ampls, freqs);
        if (res !== BrainFlowExitCodes.STATUS_OK)
        {
            throw new BrainFlowError (res, 'Could not calc psd');
        }
        return [ampls, freqs];
    }

    public static getPsdWelch(data: number[], nfft: number, overlap: number, samplingRate: number,
        windowType: WindowOperations): [number[], number[]]
    {
        if (!Number.isInteger(nfft) || nfft < 2 || nfft > data.length || nfft % 2 !== 0 ||
            !Number.isInteger(overlap) || overlap < 0 || overlap >= nfft)
        {
            throw new BrainFlowError (
                BrainFlowExitCodes.INVALID_ARGUMENTS_ERROR, 'Invalid Welch segment size or overlap');
        }
        const outputLen = nfft / 2 + 1;
        const ampls = [...new Array (outputLen).fill(0)];
        const freqs = [...new Array (outputLen).fill(0)];
        const res = DataHandlerDLL.getInstance().getPsdWelch(
            data, data.length, nfft, overlap, samplingRate, windowType, ampls, freqs);
        if (res !== BrainFlowExitCodes.STATUS_OK)
        {
            throw new BrainFlowError (res, 'Could not calc psd');
        }
        return [ampls, freqs];
    }

    public static getBandPower(
        psd: [number[], number[]], startFreq: number, stopFreq: number): number
    {
        if (!Array.isArray(psd) || psd.length !== 2)
        {
            throw new BrainFlowError (BrainFlowExitCodes.INVALID_ARGUMENTS_ERROR, 'Invalid PSD pair');
        }
        this.checkPairedArrays(psd[0], psd[1]);
        const output = [0];
        const res = DataHandlerDLL.getInstance().getBandPower(
            psd[0], psd[1], psd[0].length, startFreq, stopFreq, output);
        if (res !== BrainFlowExitCodes.STATUS_OK)
        {
            throw new BrainFlowError (res, 'Could not calc band power');
        }
        return output[0];
    }

    public static performWaveletTransform(data: number[], wavelet: WaveletTypes,
        decompositionLevel: number, extension: WaveletExtensionTypes): [number[], number[]]
    {
        if (!Number.isInteger(decompositionLevel) || decompositionLevel < 1 || decompositionLevel > 100)
        {
            throw new BrainFlowError (BrainFlowExitCodes.INVALID_ARGUMENTS_ERROR, 'Invalid decomposition level');
        }
        const waveletCoeffs = [...new Array (data.length + 2 * decompositionLevel * (40 + 1)).fill(0)];
        const lengths = [...new Array (decompositionLevel + 1).fill(0)];
        const res = DataHandlerDLL.getInstance().performWaveletTransform(
            data, data.length, wavelet, decompositionLevel, extension, waveletCoeffs, lengths);
        if (res !== BrainFlowExitCodes.STATUS_OK)
        {
            throw new BrainFlowError (res, 'Could not calc wavelet transform');
        }
        const sum = lengths.reduce((a: number, b: number) => { return a + b; }, 0);
        const coeffsNew = waveletCoeffs.slice(0, sum);
        return [coeffsNew, lengths];
    }

    public static performInverseWaveletTransform(waveletData: [number[], number[]],
        originalLen: number, wavelet: WaveletTypes, decompositionLevel: number,
        extension: WaveletExtensionTypes): number[]
    {
        if (!Number.isInteger(originalLen) || originalLen < 1 || originalLen > 2147483647 ||
            !Number.isInteger(decompositionLevel) || decompositionLevel < 1 || decompositionLevel > 100 ||
            !Array.isArray(waveletData) || waveletData.length !== 2 ||
            !Array.isArray(waveletData[0]) || !Array.isArray(waveletData[1]) ||
            originalLen > waveletData[0].length || waveletData[0].length > 2147483647 ||
            waveletData[1].length !== decompositionLevel + 1 ||
            waveletData[1].some(n => !Number.isInteger(n) || n < 1 || n > 2147483647) ||
            waveletData[1].reduce((a, b) => a + b, 0) !== waveletData[0].length)
        {
            throw new BrainFlowError (BrainFlowExitCodes.INVALID_ARGUMENTS_ERROR, 'Invalid wavelet metadata');
        }
        const output = [...new Array (originalLen).fill(0)];
        const res = DataHandlerDLL.getInstance().performInverseWaveletTransformChecked(waveletData[0],
            waveletData[0].length, originalLen, wavelet, decompositionLevel, extension,
            waveletData[1], waveletData[1].length, output, output.length);
        if (res !== BrainFlowExitCodes.STATUS_OK)
        {
            throw new BrainFlowError (res, 'Could not calc inverse wavelet transform');
        }
        return output;
    }

    public static restoreDataFromWaveletDetailedCoeffs(data: number[], wavelet: WaveletTypes,
        decompositionLevel: number, levelToRestore: number): number[]
    {
        const output = [...new Array (data.length).fill(0)];
        const res = DataHandlerDLL.getInstance().restoreDataFromWaveletDetailedCoeffs(
            data, data.length, wavelet, decompositionLevel, levelToRestore, output);
        if (res !== BrainFlowExitCodes.STATUS_OK)
        {
            throw new BrainFlowError (res, 'Could not restore data from wavelet');
        }
        return output;
    }

    public static detectPeaksZScore(
        data: number[], lag = 5, threshold = 3.5, influence = 0.1): number[]
    {
        const output = [...new Array (data.length).fill(0)];
        const res = DataHandlerDLL.getInstance().detectPeaksZScore(
            data, data.length, lag, threshold, influence, output);
        if (res !== BrainFlowExitCodes.STATUS_OK)
        {
            throw new BrainFlowError (res, 'Could not detect peaks');
        }
        return output;
    }

    public static performIca(data: number[][], numComponents: number,
        channels: number[]): [number[][], number[][], number[][], number[][]]
    {
        const columns = DataFilter.checkMatrix(data);
        DataFilter.checkChannels(data, channels, columns);
        if (!Number.isInteger(numComponents) || numComponents < 2 || numComponents > channels.length ||
            columns < 2 || channels.length * numComponents > 2147483647)
        {
            throw new BrainFlowError (BrainFlowExitCodes.INVALID_ARGUMENTS_ERROR, 'Invalid ICA dimensions');
        }
        var i: number;
        var j: number;
        const data1D = [...new Array (columns * channels.length).fill(0)];
        const w = [...new Array (numComponents * numComponents).fill(0)];
        const k = [...new Array (channels.length * numComponents).fill(0)];
        const a = [...new Array (numComponents * channels.length).fill(0)];
        const s = [...new Array (columns * numComponents).fill(0)];

        for (i = 0; i < channels.length; i++)
        {
            for (j = 0; j < columns; j++)
            {
                data1D[j + columns * i] = data[channels[i]][j];
            }
        }

        const res = DataHandlerDLL.getInstance().performIca(
            data1D, channels.length, columns, numComponents, w, k, a, s);
        if (res !== BrainFlowExitCodes.STATUS_OK)
        {
            throw new BrainFlowError (res, 'Could not perform ica');
        }
        const wOut: number[][] = [];
        while (w.length)
            wOut.push(w.splice(0, numComponents));
        const kOut: number[][] = [];
        while (k.length)
            kOut.push(k.splice(0, channels.length));
        const aOut: number[][] = [];
        while (a.length)
            aOut.push(a.splice(0, numComponents));
        const sOut: number[][] = [];
        while (s.length)
            sOut.push(s.splice(0, columns));
        return [wOut, kOut, aOut, sOut];
    }

    public static detrend(data: number[], detrendOperation: DetrendOperations)
    {
        const res = DataHandlerDLL.getInstance().detrend(data, data.length, detrendOperation);
        if (res !== BrainFlowExitCodes.STATUS_OK)
        {
            throw new BrainFlowError (res, 'Could not detrend');
        }
    }

    public static calcStddev(data: number[], startPos: number, stopPos: number): number
    {
        if (!Number.isInteger(startPos) || !Number.isInteger(stopPos) ||
            startPos < 0 || stopPos <= startPos || stopPos > data.length)
        {
            throw new BrainFlowError (BrainFlowExitCodes.INVALID_ARGUMENTS_ERROR, 'Invalid standard deviation span');
        }
        const output = [0];
        const res = DataHandlerDLL.getInstance().calcStddev(data, startPos, stopPos, output);
        if (res !== BrainFlowExitCodes.STATUS_OK)
        {
            throw new BrainFlowError (res, 'Could not calc stddev');
        }
        return output[0];
    }

    public static getActivityIndex(
        accelX: number[], accelY: number[], accelZ: number[],
        samplingRate: number, period: number = 0,
        noiseVarX: number = 0, noiseVarY: number = 0, noiseVarZ: number = 0): number[]
    {
        if (accelX.length !== accelY.length || accelX.length !== accelZ.length)
        {
            throw new BrainFlowError (
                BrainFlowExitCodes.INVALID_ARGUMENTS_ERROR, "arrays lengths must match");
        }
        if (accelX.length === 0)
        {
            throw new BrainFlowError (
                BrainFlowExitCodes.INVALID_ARGUMENTS_ERROR, "input arrays must not be empty");
        }
        if (!Number.isInteger(samplingRate) || samplingRate <= 0 || accelX.length < samplingRate)
        {
            throw new BrainFlowError (
                BrainFlowExitCodes.INVALID_ARGUMENTS_ERROR, "invalid sampling rate or data shorter than 1 second");
        }
        if (period <= 0)
        {
            period = accelX.length - (accelX.length % samplingRate);
        }
        if (!Number.isInteger(period))
        {
            throw new BrainFlowError (
                BrainFlowExitCodes.INVALID_ARGUMENTS_ERROR, "period must be an integer");
        }
        if (period < samplingRate || accelX.length < period || (period % samplingRate !== 0))
        {
            throw new BrainFlowError (
                BrainFlowExitCodes.INVALID_ARGUMENTS_ERROR, "invalid period or data length shorter than period");
        }
        if (noiseVarX < 0 || noiseVarY < 0 || noiseVarZ < 0)
        {
            throw new BrainFlowError (
                BrainFlowExitCodes.INVALID_ARGUMENTS_ERROR, "noise variances must be non-negative");
        }
        const numEpochs = Math.trunc(accelX.length / period);
        if (numEpochs === 0)
        {
            throw new BrainFlowError (
                BrainFlowExitCodes.INVALID_ARGUMENTS_ERROR, "data length is shorter than period");
        }
        const output = [...new Array (numEpochs).fill(0)];
        const res = DataHandlerDLL.getInstance().getActivityIndex(
            accelX, accelY, accelZ, accelX.length, samplingRate, period,
            noiseVarX, noiseVarY, noiseVarZ, output);
        if (res !== BrainFlowExitCodes.STATUS_OK)
        {
            throw new BrainFlowError (res, 'Could not calc activity index');
        }
        return output;
    }

    public static rereferenceChannels(
        data: number[][], channels: number[], referenceChannels: number[]): void
    {
        const columns = DataFilter.checkMatrix(data);
        DataFilter.checkChannels(data, channels, columns);
        DataFilter.checkChannels(data, referenceChannels, columns);
        const flat = data.flat();
        const res = DataHandlerDLL.getInstance().rereferenceChannels(
            flat, data.length, columns, channels, channels.length, referenceChannels,
            referenceChannels.length);
        if (res !== BrainFlowExitCodes.STATUS_OK)
        {
            throw new BrainFlowError (res, 'Could not rereference channels');
        }
        var i: number;
        var j: number;
        for (i = 0; i < data.length; i++)
        {
            for (j = 0; j < columns; j++)
            {
                data[i][j] = flat[i * columns + j];
            }
        }
    }
}
