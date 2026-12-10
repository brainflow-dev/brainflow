package brainflow;

import java.nio.file.Path;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.HashSet;
import java.util.List;
import java.util.Set;

import org.apache.commons.lang3.SystemUtils;
import org.apache.commons.lang3.tuple.ImmutablePair;
import org.apache.commons.lang3.tuple.MutablePair;
import org.apache.commons.lang3.tuple.Pair;
import org.apache.commons.math3.complex.Complex;
import org.apache.commons.math3.transform.TransformUtils;

import com.sun.jna.Library;
import com.sun.jna.Native;

/**
 * DataFilter class to perform signal processing
 */
@SuppressWarnings ("deprecation")
public class DataFilter
{
    private static final List<Pair<Double, Double>> STANDARD_BANDS = Arrays.asList (
            ImmutablePair.of (2.0, 4.0), ImmutablePair.of (4.0, 8.0), ImmutablePair.of (8.0, 13.0),
            ImmutablePair.of (13.0, 30.0), ImmutablePair.of (30.0, 45.0));

    private static int checked_product (int first, int second) throws BrainFlowError
    {
        long count = (long) first * second;
        if (first < 0 || second < 0 || count > Integer.MAX_VALUE)
        {
            throw new BrainFlowError ("Array dimensions exceed the native integer range",
                    BrainFlowExitCode.INVALID_ARGUMENTS_ERROR.get_code ());
        }
        return (int) count;
    }

    private static int selected_columns (double[][] data, int[] channels) throws BrainFlowError
    {
        if (data == null || channels == null || channels.length == 0)
        {
            throw new BrainFlowError ("Channels must select nonempty data",
                    BrainFlowExitCode.INVALID_ARGUMENTS_ERROR.get_code ());
        }
        int columns = -1;
        for (int channel : channels)
        {
            if (channel < 0 || channel >= data.length || data[channel] == null ||
                    data[channel].length == 0 || (columns >= 0 && data[channel].length != columns))
            {
                throw new BrainFlowError ("Selected channels must have equal nonzero sample counts",
                        BrainFlowExitCode.INVALID_ARGUMENTS_ERROR.get_code ());
            }
            columns = data[channel].length;
        }
        checked_product (channels.length, columns);
        return columns;
    }

    private static double[] select_data (double[][] data, int[] channels, int cols) throws BrainFlowError
    {
        double[] selected = new double[checked_product (channels.length, cols)];
        for (int i = 0; i < channels.length; i++)
        {
            System.arraycopy (data[channels[i]], 0, selected, i * cols, cols);
        }
        return selected;
    }

    private static int quality_columns (double[][] data, int[] channels, int sampling_rate,
            SignalQualityOptions options) throws BrainFlowError
    {
        int cols = selected_columns (data, channels);
        if (cols < 2 || sampling_rate < 1 || options == null)
        {
            throw new BrainFlowError ("Invalid signal quality input", BrainFlowExitCode.INVALID_ARGUMENTS_ERROR.get_code ());
        }
        Set<Integer> seen = new HashSet<> ();
        for (int channel : channels)
        {
            if (!seen.add (channel))
            {
                throw new BrainFlowError ("Duplicate channel", BrainFlowExitCode.INVALID_ARGUMENTS_ERROR.get_code ());
            }
        }
        return cols;
    }

    private interface DllInterface extends Library
    {
        int perform_lowpass (double[] data, int data_len, int sampling_rate, double cutoff, int order, int filter_type,
                double ripple);

        int perform_highpass (double[] data, int data_len, int sampling_rate, double cutoff, int order, int filter_type,
                double ripple);

        int perform_bandpass (double[] data, int data_len, int sampling_rate, double start_freq, double stop_freq,
                int order, int filter_type, double ripple);

        int perform_bandstop (double[] data, int data_len, int sampling_rate, double start_freq, double stop_freq,
                int order, int filter_type, double ripple);

        int perform_rolling_filter (double[] data, int data_len, int period, int operation);

        int detrend (double[] data, int data_len, int operation);

        int perform_downsampling (double[] data, int data_len, int period, int operation, double[] filtered_data);

        int restore_data_from_wavelet_detailed_coeffs (double[] data, int data_len, int wavelet,
                int decomposition_level, int level_to_restore, double[] output);

        int detect_peaks_z_score (double[] data, int data_len, int lag, double threshold, double influence,
                double[] output);

        int remove_environmental_noise (double[] data, int data_len, int sampling_rate, int noise_type);

        int perform_wavelet_transform (double[] data, int data_len, int wavelet, int decomposition_level, int extention,
                double[] output_data, int[] decomposition_lengths);

        int perform_inverse_wavelet_transform_checked (double[] wavelet_coeffs, int coeff_count,
                int original_data_len, int wavelet, int decomposition_level, int extension,
                int[] decomposition_lengths, int lengths_count, double[] output_data, int output_count);

        int perform_wavelet_denoising (double[] data, int data_len, int wavelet, int decomposition_level,
                int wavelet_denoising, int threshold, int extenstion_type, int noise_level);

        int get_csp (double[] data, double[] labels, int n_epochs, int n_channels, int n_times, double[] output_filters,
                double[] output_eigenvalues);

        int get_window (int window_function, int window_len, double[] window_data);

        int perform_fft (double[] data, int data_len, int window, double[] output_re, double[] output_im);

        int perform_ifft (double[] re, double[] im, int data_len, double[] data);

        int write_file (double[] data, int num_rows, int num_cols, String file_name, String file_mode);

        int read_file (double[] data, int[] num_rows, int[] num_cols, String file_name, int max_elements);

        int set_log_level_data_handler (int log_level);

        int set_log_file_data_handler (String log_file);

        int calc_stddev (double[] data, int start_pos, int end_pos, double[] output);

        int get_railed_percentage (double[] data, int len, int gain, double[] output);

        int get_num_elements_in_file (String file_name, int[] num_elements);

        int get_nearest_power_of_two (int value, int[] output);

        int get_psd (double[] data, int len, int sampling_rate, int window, double[] ampls, double[] freqs);

        int get_psd_welch (double[] data, int len, int nfft, int overlap, int sampling_rate, int window, double[] ampls,
                double[] freqs);

        int get_custom_band_powers (double[] data, int rows, int cols, double[] start_freqs, double[] stop_freqs,
                int num_bands, int sampling_rate, int apply_filters, double[] avgs, double[] stddevs);

        int get_signal_quality_flat (double[] data, int rows, int cols, int sampling_rate, int enable_clipping,
                double lower_bound, double upper_bound, double max_clipped_percentage, double flatline_tolerance,
                double max_flatline_seconds, int min_channels, int[] flags, double[] measurements);

        int get_custom_band_powers_with_quality_flat (double[] data, int rows, int cols, double[] starts, double[] stops,
                int num_bands, int sampling_rate, int apply_filters, int enable_clipping, double lower_bound,
                double upper_bound, double max_clipped_percentage, double flatline_tolerance, double max_flatline_seconds,
                int min_channels, double[] avgs, double[] stddevs, int[] flags, double[] measurements, int[] valid);

        int get_band_power (double[] ampls, double[] freqs, int len, double start_freq, double stop_freq,
                double[] output);

        int get_oxygen_level (double[] ppg_ir, double[] ppg_red, int len, int sampling_rate, double coef1, double coef2,
                double coef3, double[] output);

        int get_heart_rate (double[] ppg_ir, double[] ppg_red, int len, int sampling_rate, int fft_size,
                double[] output);

        int perform_ica (double[] data, int rows, int cols, int num_components, double[] w, double[] k, double[] a,
                double[] s);

        int rereference_channels (double[] data, int rows, int cols, int[] channels, int channels_len,
                int[] reference_channels, int reference_channels_len);

        int get_activity_index (double[] accel_x, double[] accel_y, double[] accel_z, int data_len, int sampling_rate, int period,
                double noise_var_x, double noise_var_y, double noise_var_z, double[] output);

        int get_version_data_handler (byte[] version, int[] len, int max_len);

        int log_message_data_handler (int log_level, String message);
    }

    private static DllInterface instance;

    static
    {
        boolean is_os_android = "The Android Project".equals (System.getProperty ("java.specification.vendor"));

        String lib_name = "libDataHandler.so";
        if (SystemUtils.IS_OS_WINDOWS)
        {
            lib_name = "DataHandler.dll";

        } else if (SystemUtils.IS_OS_MAC)
        {
            lib_name = "libDataHandler.dylib";
        }

        if (is_os_android)
        {
            lib_name = "DataHandler";
        } else
        {
            // need to extract libraries from jar
            Path lib_path = JarHelper.unpack_from_jar (lib_name);
            if (lib_path != null)
            {
                lib_name = lib_path.toString ();
            }
        }
        instance = Native.loadLibrary (lib_name, DllInterface.class);
    }

    /**
     * enable Data logger with level INFO
     */
    public static void enable_data_logger () throws BrainFlowError
    {
        set_log_level (2);
    }

    /**
     * Get version
     */
    public static String get_version () throws BrainFlowError
    {
        int[] len = new int[1];
        byte[] str = new byte[64];
        int ec = instance.get_version_data_handler (str, len, 64);
        if (ec != BrainFlowExitCode.STATUS_OK.get_code ())
        {
            throw new BrainFlowError ("Error in get_version", ec);
        }
        String version = new String (str, 0, len[0]);
        return version;
    }

    /**
     * enable Data logger with level TRACE
     */
    public static void enable_dev_data_logger () throws BrainFlowError
    {
        set_log_level (0);
    }

    /**
     * disable Data logger
     */
    public static void disable_data_logger () throws BrainFlowError
    {
        set_log_level (6);
    }

    /**
     * redirect logger from stderr to a file
     */
    public static void set_log_file (String log_file) throws BrainFlowError
    {
        int ec = instance.set_log_file_data_handler (log_file);
        if (ec != BrainFlowExitCode.STATUS_OK.get_code ())
        {
            throw new BrainFlowError ("Error in set_log_file", ec);
        }
    }

    /**
     * calc stddev
     */
    public static double calc_stddev (double[] data, int start_pos, int end_pos) throws BrainFlowError
    {
        if (data == null || start_pos < 0 || end_pos <= start_pos || end_pos > data.length)
        {
            throw new BrainFlowError ("Invalid standard deviation span",
                    BrainFlowExitCode.INVALID_ARGUMENTS_ERROR.get_code ());
        }
        double[] output = new double[1];
        int ec = instance.calc_stddev (data, start_pos, end_pos, output);
        if (ec != BrainFlowExitCode.STATUS_OK.get_code ())
        {
            throw new BrainFlowError ("Error in calc_stddev", ec);
        }
        return output[0];
    }

    /**
     * get oxygen level
     */
    public static double get_oxygen_level (double[] ppg_ir, double[] ppg_red, int sampling_rate, double coef1,
            double coef2, double coef3) throws BrainFlowError
    {
        if (ppg_ir.length != ppg_red.length)
        {
            throw new BrainFlowError ("Error in get_oxygen_level",
                    BrainFlowExitCode.INVALID_ARGUMENTS_ERROR.get_code ());
        }
        double[] output = new double[1];
        int ec = instance.get_oxygen_level (ppg_ir, ppg_red, ppg_ir.length, sampling_rate, coef1, coef2, coef3, output);
        if (ec != BrainFlowExitCode.STATUS_OK.get_code ())
        {
            throw new BrainFlowError ("Error in get_oxygen_level", ec);
        }
        return output[0];
    }

    /**
     * get oxygen level
     */
    public static double get_oxygen_level (double[] ppg_ir, double[] ppg_red, int sampling_rate) throws BrainFlowError
    {
        return get_oxygen_level (ppg_ir, ppg_red, sampling_rate, 1.5958422, -34.6596622, 112.6898759);
    }

    /**
     * get heart rate
     */
    public static double get_heart_rate (double[] ppg_ir, double[] ppg_red, int sampling_rate, int fft_size)
            throws BrainFlowError
    {
        if (ppg_ir.length != ppg_red.length)
        {
            throw new BrainFlowError ("Error in get_heart_rate", BrainFlowExitCode.INVALID_ARGUMENTS_ERROR.get_code ());
        }
        double[] output = new double[1];
        int ec = instance.get_heart_rate (ppg_ir, ppg_red, ppg_ir.length, sampling_rate, fft_size, output);
        if (ec != BrainFlowExitCode.STATUS_OK.get_code ())
        {
            throw new BrainFlowError ("Error in get_heart_rate", ec);
        }
        return output[0];
    }

    /**
     * get railed percentage
     */
    public static double get_railed_percentage (double[] data, int len, int gain) throws BrainFlowError
    {
        if (data == null || len < 0 || len > data.length)
        {
            throw new BrainFlowError ("Railed percentage length is outside the data array",
                    BrainFlowExitCode.INVALID_ARGUMENTS_ERROR.get_code ());
        }
        double[] output = new double[1];
        int ec = instance.get_railed_percentage (data, len, gain, output);
        if (ec != BrainFlowExitCode.STATUS_OK.get_code ())
        {
            throw new BrainFlowError ("Error in set_log_file", ec);
        }
        return output[0];
    }

    /**
     * send user defined strings to BrainFlow logger
     */
    public static void log_message (int log_level, String message) throws BrainFlowError
    {
        int ec = instance.log_message_data_handler (log_level, message);
        if (ec != BrainFlowExitCode.STATUS_OK.get_code ())
        {
            throw new BrainFlowError ("Error in log_message", ec);
        }
    }

    /**
     * set log level
     */
    public static void set_log_level (int log_level) throws BrainFlowError
    {
        int ec = instance.set_log_level_data_handler (log_level);
        if (ec != BrainFlowExitCode.STATUS_OK.get_code ())
        {
            throw new BrainFlowError ("Error in set_log_level", ec);
        }
    }

    /**
     * set log level
     */
    public static void set_log_level (LogLevels log_level) throws BrainFlowError
    {
        set_log_level (log_level.get_code ());
    }

    /**
     * perform lowpass filter in-place
     */
    public static void perform_lowpass (double[] data, int sampling_rate, double cutoff, int order, int filter_type,
            double ripple) throws BrainFlowError
    {
        int ec = instance.perform_lowpass (data, data.length, sampling_rate, cutoff, order, filter_type, ripple);
        if (ec != BrainFlowExitCode.STATUS_OK.get_code ())
        {
            throw new BrainFlowError ("Failed to apply filter", ec);
        }
    }

    /**
     * perform lowpass filter in-place
     */
    public static void perform_lowpass (double[] data, int sampling_rate, double cutoff, int order,
            FilterTypes filter_type, double ripple) throws BrainFlowError
    {
        perform_lowpass (data, sampling_rate, cutoff, order, filter_type.get_code (), ripple);
    }

    /**
     * perform highpass filter in-place
     */
    public static void perform_highpass (double[] data, int sampling_rate, double cutoff, int order, int filter_type,
            double ripple) throws BrainFlowError
    {
        int ec = instance.perform_highpass (data, data.length, sampling_rate, cutoff, order, filter_type, ripple);
        if (ec != BrainFlowExitCode.STATUS_OK.get_code ())
        {
            throw new BrainFlowError ("Failed to apply filter", ec);
        }
    }

    /**
     * perform highpass filter in-place
     */
    public static void perform_highpass (double[] data, int sampling_rate, double cutoff, int order,
            FilterTypes filter_type, double ripple) throws BrainFlowError
    {
        perform_highpass (data, sampling_rate, cutoff, order, filter_type.get_code (), ripple);
    }

    /**
     * perform bandpass filter in-place
     */
    public static void perform_bandpass (double[] data, int sampling_rate, double start_freq, double stop_freq,
            int order, int filter_type, double ripple) throws BrainFlowError
    {
        int ec = instance.perform_bandpass (data, data.length, sampling_rate, start_freq, stop_freq, order, filter_type,
                ripple);
        if (ec != BrainFlowExitCode.STATUS_OK.get_code ())
        {
            throw new BrainFlowError ("Failed to apply filter", ec);
        }
    }

    /**
     * perform bandpass filter in-place
     */
    public static void perform_bandpass (double[] data, int sampling_rate, double start_freq, double stop_freq,
            int order, FilterTypes filter_type, double ripple) throws BrainFlowError
    {
        perform_bandpass (data, sampling_rate, start_freq, stop_freq, order, filter_type.get_code (), ripple);
    }

    /**
     * perform bandstop filter in-place
     */
    public static void perform_bandstop (double[] data, int sampling_rate, double start_freq, double stop_freq,
            int order, int filter_type, double ripple) throws BrainFlowError
    {
        int ec = instance.perform_bandstop (data, data.length, sampling_rate, start_freq, stop_freq, order, filter_type,
                ripple);
        if (ec != BrainFlowExitCode.STATUS_OK.get_code ())
        {
            throw new BrainFlowError ("Failed to apply filter", ec);
        }
    }

    /**
     * perform bandstop filter in-place
     */
    public static void perform_bandstop (double[] data, int sampling_rate, double start_freq, double stop_freq,
            int order, FilterTypes filter_type, double ripple) throws BrainFlowError
    {
        perform_bandstop (data, sampling_rate, start_freq, stop_freq, order, filter_type.get_code (), ripple);
    }

    /**
     * perform moving average or moving median filter in-place
     */
    public static void perform_rolling_filter (double[] data, int period, int operation) throws BrainFlowError
    {
        int ec = instance.perform_rolling_filter (data, data.length, period, operation);
        if (ec != BrainFlowExitCode.STATUS_OK.get_code ())
        {
            throw new BrainFlowError ("Failed to apply filter", ec);
        }
    }

    /**
     * perform moving average or moving median filter in-place
     */
    public static void perform_rolling_filter (double[] data, int period, AggOperations operation) throws BrainFlowError
    {
        perform_rolling_filter (data, period, operation.get_code ());
    }

    /**
     * subtract trend from data in-place
     */
    public static void detrend (double[] data, int operation) throws BrainFlowError
    {
        int ec = instance.detrend (data, data.length, operation);
        if (ec != BrainFlowExitCode.STATUS_OK.get_code ())
        {
            throw new BrainFlowError ("Failed to detrend", ec);
        }
    }

    /**
     * subtract trend from data in-place
     */
    public static void detrend (double[] data, DetrendOperations operation) throws BrainFlowError
    {
        detrend (data, operation.get_code ());
    }

    /**
     * perform data downsampling, it doesnt apply lowpass filter for you, it just
     * aggregates several data points
     */
    public static double[] perform_downsampling (double[] data, int period, int operation) throws BrainFlowError
    {
        if (period <= 0)
        {
            throw new BrainFlowError ("Invalid period", BrainFlowExitCode.INVALID_ARGUMENTS_ERROR.get_code ());
        }
        if (data.length / period <= 0)
        {
            throw new BrainFlowError ("Invalid data size", BrainFlowExitCode.INVALID_ARGUMENTS_ERROR.get_code ());
        }
        double[] downsampled_data = new double[data.length / period];
        int ec = instance.perform_downsampling (data, data.length, period, operation, downsampled_data);
        if (ec != BrainFlowExitCode.STATUS_OK.get_code ())
        {
            throw new BrainFlowError ("Failed to perform downsampling", ec);
        }
        return downsampled_data;
    }

    /**
     * restore data from a single wavelet coeff
     */
    public static double[] restore_data_from_wavelet_detailed_coeffs (double[] data, int wavelet,
            int decomposition_level, int level_to_restore) throws BrainFlowError
    {
        double[] restored_data = new double[data.length];
        int ec = instance.restore_data_from_wavelet_detailed_coeffs (data, data.length, wavelet, decomposition_level,
                level_to_restore, restored_data);
        if (ec != BrainFlowExitCode.STATUS_OK.get_code ())
        {
            throw new BrainFlowError ("Failed to perform restore_data_from_wavelet_detailed_coeffs", ec);
        }
        return restored_data;
    }

    /**
     * restore data from a single wavelet coeff
     */
    public static double[] restore_data_from_wavelet_detailed_coeffs (double[] data, WaveletTypes wavelet,
            int decomposition_level, int level_to_restore) throws BrainFlowError
    {
        return restore_data_from_wavelet_detailed_coeffs (data, wavelet.get_code (), decomposition_level,
                level_to_restore);
    }

    /**
     * peak detection using z score algorithm
     */
    public static double[] detect_peaks_z_score (double[] data, int lag, double threshold, double influence)
            throws BrainFlowError
    {
        double[] peaks = new double[data.length];
        int ec = instance.detect_peaks_z_score (data, data.length, lag, threshold, influence, peaks);
        if (ec != BrainFlowExitCode.STATUS_OK.get_code ())
        {
            throw new BrainFlowError ("Failed to perform detect_peaks_z_score", ec);
        }
        return peaks;
    }

    /**
     * perform data downsampling, it doesnt apply lowpass filter for you, it just
     * aggregates several data points
     */
    public static double[] perform_downsampling (double[] data, int period, AggOperations operation)
            throws BrainFlowError
    {
        return perform_downsampling (data, period, operation.get_code ());
    }

    /**
     * removes noise using notch filter
     */
    public static void remove_environmental_noise (double[] data, int sampling_rate, int noise_type)
            throws BrainFlowError
    {
        int ec = instance.remove_environmental_noise (data, data.length, sampling_rate, noise_type);
        if (ec != BrainFlowExitCode.STATUS_OK.get_code ())
        {
            throw new BrainFlowError ("Failed to remove noise", ec);
        }
    }

    /**
     * removes noise using notch filter
     */
    public static void remove_environmental_noise (double[] data, int sampling_rate, NoiseTypes noise_type)
            throws BrainFlowError
    {
        remove_environmental_noise (data, sampling_rate, noise_type.get_code ());
    }

    /**
     * perform wavelet based denoising in-place
     */
    public static void perform_wavelet_denoising (double[] data, int wavelet, int decomposition_level,
            int wavelet_denoising, int threshold, int extenstion_type, int noise_level) throws BrainFlowError
    {
        int ec = instance.perform_wavelet_denoising (data, data.length, wavelet, decomposition_level, wavelet_denoising,
                threshold, extenstion_type, noise_level);
        if (ec != BrainFlowExitCode.STATUS_OK.get_code ())
        {
            throw new BrainFlowError ("Failed to perform denoising", ec);
        }
    }

    /**
     * perform wavelet based denoising in-place
     */
    public static void perform_wavelet_denoising (double[] data, WaveletTypes wavelet, int decomposition_level,
            WaveletDenoisingTypes wavelet_denoising, ThresholdTypes threshold, WaveletExtensionTypes extenstion_type,
            NoiseEstimationLevelTypes noise_level) throws BrainFlowError
    {
        perform_wavelet_denoising (data, wavelet.get_code (), decomposition_level, wavelet_denoising.get_code (),
                threshold.get_code (), extenstion_type.get_code (), noise_level.get_code ());
    }

    /**
     * perform wavelet transform
     */
    public static Pair<double[], int[]> perform_wavelet_transform (double[] data, int wavelet, int decomposition_level,
            int extension) throws BrainFlowError
    {
        if (data == null || data.length == 0 || decomposition_level <= 0 ||
                decomposition_level > 100 ||
                (long) data.length + 82L * decomposition_level > Integer.MAX_VALUE)
        {
            throw new BrainFlowError ("Invalid decomposition level",
                    BrainFlowExitCode.INVALID_ARGUMENTS_ERROR.get_code ());
        }
        int[] lengths = new int[decomposition_level + 1];
        double[] output_array = new double[data.length + 2 * decomposition_level * (40 + 1)];
        int ec = instance.perform_wavelet_transform (data, data.length, wavelet, decomposition_level, extension,
                output_array, lengths);
        if (ec != BrainFlowExitCode.STATUS_OK.get_code ())
        {
            throw new BrainFlowError ("Failed to perform wavelet transform", ec);
        }
        int total_sum = 0;
        for (int val : lengths)
        {
            total_sum += val;
        }
        Pair<double[], int[]> res = new MutablePair<double[], int[]> (Arrays.copyOfRange (output_array, 0, total_sum),
                lengths);
        return res;
    }

    /**
     * perform wavelet transform
     */
    public static Pair<double[], int[]> perform_wavelet_transform (double[] data, WaveletTypes wavelet,
            int decomposition_level, WaveletExtensionTypes extension) throws BrainFlowError
    {
        return perform_wavelet_transform (data, wavelet.get_code (), decomposition_level, extension.get_code ());

    }

    /**
     * perform inverse wavelet transform
     */
    public static double[] perform_inverse_wavelet_transform (Pair<double[], int[]> wavelet_output,
            int original_data_len, int wavelet, int decomposition_level, int extension) throws BrainFlowError
    {
        if (decomposition_level <= 0 || decomposition_level > 100 || original_data_len <= 0 ||
                wavelet_output == null || wavelet_output.getLeft () == null ||
                wavelet_output.getRight () == null || wavelet_output.getRight ().length != decomposition_level + 1 ||
                original_data_len > wavelet_output.getLeft ().length)
        {
            throw new BrainFlowError ("Invalid wavelet metadata",
                    BrainFlowExitCode.INVALID_ARGUMENTS_ERROR.get_code ());
        }
        long coeff_count = 0;
        for (int length : wavelet_output.getRight ())
        {
            if (length <= 0)
            {
                throw new BrainFlowError ("Invalid wavelet block length",
                        BrainFlowExitCode.INVALID_ARGUMENTS_ERROR.get_code ());
            }
            coeff_count += length;
        }
        if (coeff_count != wavelet_output.getLeft ().length)
        {
            throw new BrainFlowError ("Wavelet coefficient lengths do not match",
                    BrainFlowExitCode.INVALID_ARGUMENTS_ERROR.get_code ());
        }
        double[] output_array = new double[original_data_len];
        int ec = instance.perform_inverse_wavelet_transform_checked (wavelet_output.getLeft (),
                wavelet_output.getLeft ().length, original_data_len, wavelet, decomposition_level, extension,
                wavelet_output.getRight (), wavelet_output.getRight ().length, output_array, output_array.length);
        if (ec != BrainFlowExitCode.STATUS_OK.get_code ())
        {
            throw new BrainFlowError ("Failed to perform inverse wavelet transform", ec);
        }
        return output_array;
    }

    /**
     * perform inverse wavelet transform
     */
    public static double[] perform_inverse_wavelet_transform (Pair<double[], int[]> wavelet_output,
            int original_data_len, WaveletTypes wavelet, int decomposition_level, WaveletExtensionTypes extension)
            throws BrainFlowError
    {
        return perform_inverse_wavelet_transform (wavelet_output, original_data_len, wavelet.get_code (),
                decomposition_level, extension.get_code ());
    }

    /**
     * get common spatial filters
     */
    public static Pair<double[][], double[]> get_csp (double[][][] data, double[] labels) throws BrainFlowError
    {
        if (data == null || data.length == 0 || labels == null || labels.length != data.length ||
                data[0] == null || data[0].length == 0 || data[0][0] == null || data[0][0].length == 0)
        {
            throw new BrainFlowError ("CSP requires one label per nonempty epoch",
                    BrainFlowExitCode.INVALID_ARGUMENTS_ERROR.get_code ());
        }
        int n_epochs = data.length;
        int n_channels = data[0].length;
        int n_times = data[0][0].length;

        double[] temp_data1d = new double[checked_product (checked_product (n_epochs, n_channels), n_times)];
        for (int e = 0; e < n_epochs; e++)
        {
            if (data[e] == null || data[e].length != n_channels)
            {
                throw new BrainFlowError ("CSP epochs must have equal channel counts",
                        BrainFlowExitCode.INVALID_ARGUMENTS_ERROR.get_code ());
            }
            for (int c = 0; c < n_channels; c++)
            {
                if (data[e][c] == null || data[e][c].length != n_times)
                {
                    throw new BrainFlowError ("CSP channels must have equal sample counts",
                            BrainFlowExitCode.INVALID_ARGUMENTS_ERROR.get_code ());
                }
                for (int t = 0; t < n_times; t++)
                {
                    int idx = e * n_channels * n_times + c * n_times + t;
                    temp_data1d[idx] = data[e][c][t];
                }
            }
        }

        double[] temp_filters = new double[checked_product (n_channels, n_channels)];
        double[] output_eigenvalues = new double[n_channels];

        int ec = instance.get_csp (temp_data1d, labels, n_epochs, n_channels, n_times, temp_filters,
                output_eigenvalues);
        if (ec != BrainFlowExitCode.STATUS_OK.get_code ())
        {
            throw new BrainFlowError ("Failed to get the CSP filters", ec);
        }

        double[][] output_filters = new double[n_channels][n_channels];
        for (int i = 0; i < n_channels; i++)
        {
            for (int j = 0; j < n_channels; j++)
            {
                output_filters[i][j] = temp_filters[i * n_channels + j];
            }
        }

        Pair<double[][], double[]> res = new MutablePair<double[][], double[]> (output_filters, output_eigenvalues);
        return res;
    }

    /**
     * perform data windowing
     * 
     * @param window     window function
     * @param window_len lenght of the window function
     * @return array of the size specified in window_len
     */
    public static double[] get_window (int window, int window_len) throws BrainFlowError
    {
        double[] window_data = new double[window_len];
        int ec = instance.get_window (window, window_len, window_data);
        if (ec != BrainFlowExitCode.STATUS_OK.get_code ())
        {
            throw new BrainFlowError ("Failed to perform windowing", ec);
        }
        return window_data;
    }

    /**
     * perform data windowing
     * 
     * @param window     window function
     * @param window_len lenght of the window function
     * @return array of the size specified in window_len
     */
    public static double[] get_window (WindowOperations window, int window_len) throws BrainFlowError
    {
        return get_window (window.get_code (), window_len);
    }

    /**
     * perform direct fft
     * 
     * @param data      data for fft transform
     * @param start_pos starting position to calc fft
     * @param end_pos   end position to calc fft, total_len must be even
     * @param window    window function
     * @return array of complex values with size N / 2 + 1
     */
    public static Complex[] perform_fft (double[] data, int start_pos, int end_pos, int window) throws BrainFlowError
    {
        if ((start_pos < 0) || (end_pos > data.length) || (start_pos >= end_pos))
        {
            throw new BrainFlowError ("invalid position arguments",
                    BrainFlowExitCode.INVALID_ARGUMENTS_ERROR.get_code ());
        }
        // I didnt find a way to pass an offset using pointers, copy array
        double[] data_to_process = Arrays.copyOfRange (data, start_pos, end_pos);
        int len = data_to_process.length;
        if (len % 2 == 1)
        {
            throw new BrainFlowError ("end_pos - start_pos must be even",
                    BrainFlowExitCode.INVALID_ARGUMENTS_ERROR.get_code ());
        }
        double[][] complex_array = new double[2][];
        complex_array[0] = new double[len / 2 + 1];
        complex_array[1] = new double[len / 2 + 1];
        int ec = instance.perform_fft (data_to_process, len, window, complex_array[0], complex_array[1]);
        if (ec != BrainFlowExitCode.STATUS_OK.get_code ())
        {
            throw new BrainFlowError ("Failed to perform fft", ec);
        }
        return TransformUtils.createComplexArray (complex_array);
    }

    /**
     * perform direct fft
     * 
     * @param data      data for fft transform
     * @param start_pos starting position to calc fft
     * @param end_pos   end position to calc fft, total_len must be even
     * @param window    window function
     * @return array of complex values with size N / 2 + 1
     */
    public static Complex[] perform_fft (double[] data, int start_pos, int end_pos, WindowOperations window)
            throws BrainFlowError
    {
        return perform_fft (data, start_pos, end_pos, window.get_code ());
    }

    /**
     * perform inverse fft
     * 
     * @param data data from fft transform(array of complex values)
     * @return restored data
     */
    public static double[] perform_ifft (Complex[] data) throws BrainFlowError
    {
        double[][] complex_array = TransformUtils.createRealImaginaryArray (data);
        int len = (data.length - 1) * 2;
        double[] output = new double[len];
        int ec = instance.perform_ifft (complex_array[0], complex_array[1], len, output);
        if (ec != BrainFlowExitCode.STATUS_OK.get_code ())
        {
            throw new BrainFlowError ("Failed to perform ifft", ec);
        }
        return output;
    }

    /**
     * Calculate normalized mean powers for bands 2-4, 4-8, 8-13, 13-30, 30-45 Hz.
     * Uses get_custom_band_powers preprocessing and minimum retained data length.
     * 
     * @param data          data to process
     * @param channels      rows of data arrays which should be used in calculation
     * @param sampling_rate sampling rate
     * @param apply_filters preprocess and discard edge margins to reduce filter transients
     * @return normalized mean band powers and coefficients of variation
     */
    public static Pair<double[], double[]> get_avg_band_powers (double[][] data, int[] channels, int sampling_rate,
            boolean apply_filters) throws BrainFlowError
    {
        return get_custom_band_powers (data, STANDARD_BANDS, channels, sampling_rate, apply_filters);
    }

    /**
     * Calculate normalized mean band powers and coefficients of variation across channels.
     * Filtering demeans and applies padded, initialized zero-phase 48-52 and 58-62 Hz
     * notches only when their upper edges are below 90% of Nyquist. No automatic passband
     * is applied, so preprocessing is independent of the integration bands.
     * Margins estimated from the complete cascade impulse-response tail are excluded
     * at both ends; this estimate is not a guaranteed artifact bound. Mains notches
     * attenuate overlapping bands. Supply surrounding samples; excluding the newest
     * samples adds delay in live analysis. Without filtering, no preprocessing or trimming
     * is performed. At least max(8, 2 * get_nearest_power_of_two(sampling_rate)) samples
     * must remain. Data and edges must be finite; bands require
     * 0 &lt;= start &lt; stop &lt;= Nyquist. Means are normalized by their sum.
     * The second array is population stddev / mean of absolute channel powers, with zero
     * for zero-power bands. A zero total returns zero normalized means.
     * 
     * @param data          data to process
     * @param bands         bands to calculate
     * @param channels      rows of data arrays which should be used in calculation
     * @param sampling_rate sampling rate
     * @param apply_filters preprocess and discard edge margins to reduce filter transients
     * @return normalized mean band powers and coefficients of variation
     */
    public static Pair<double[], double[]> get_custom_band_powers (double[][] data, List<Pair<Double, Double>> bands,
            int[] channels, int sampling_rate, boolean apply_filters) throws BrainFlowError
    {
        if ((data == null) || (channels == null) || (bands == null))
        {
            throw new BrainFlowError ("data or channels or bands are null",
                    BrainFlowExitCode.INVALID_ARGUMENTS_ERROR.get_code ());
        }
        int cols = selected_columns (data, channels);
        double[] data_1d = select_data (data, channels, cols);
        double[] avgs = new double[bands.size ()];
        double[] stddevs = new double[bands.size ()];
        double[] start_freqs = new double[bands.size ()];
        double[] stop_freqs = new double[bands.size ()];
        for (int i = 0; i < bands.size (); i++)
        {
            start_freqs[i] = bands.get (i).getKey ();
            stop_freqs[i] = bands.get (i).getValue ();
        }
        int filters = (apply_filters) ? 1 : 0;
        int ec = instance.get_custom_band_powers (data_1d, channels.length, cols, start_freqs,
                stop_freqs, bands.size (), sampling_rate, filters, avgs, stddevs);
        if (ec != BrainFlowExitCode.STATUS_OK.get_code ())
        {
            throw new BrainFlowError ("Failed to get_avg_band_powers", ec);
        }
        Pair<double[], double[]> res = new MutablePair<double[], double[]> (avgs, stddevs);
        return res;
    }

    /** Inspect unique raw channels and return per-channel flags and measurements. */
    public static SignalQualityResult get_signal_quality (double[][] data, int[] channels, int sampling_rate,
            SignalQualityOptions options) throws BrainFlowError
    {
        int cols = quality_columns (data, channels, sampling_rate, options);
        int[] flags = new int[channels.length];
        double[] measurements = new double[checked_product (channels.length, 4)];
        double[] selected = select_data (data, channels, cols);
        int ec = instance.get_signal_quality_flat (selected, channels.length, cols, sampling_rate,
                options.enable_clipping ? 1 : 0, options.lower_bound, options.upper_bound,
                options.max_clipped_percentage, options.flatline_tolerance, options.max_flatline_seconds,
                options.min_channels, flags, measurements);
        if (ec != BrainFlowExitCode.STATUS_OK.get_code ())
        {
            throw new BrainFlowError ("Failed to calculate signal quality", ec);
        }
        return new SignalQualityResult (channels, flags, measurements, options);
    }

    public static SignalQualityResult get_signal_quality (double[][] data, int[] channels, int sampling_rate)
            throws BrainFlowError
    {
        return get_signal_quality (data, channels, sampling_rate, new SignalQualityOptions ());
    }

    /** Calculate band powers over whole accepted channels. Invalid results have null powers. */
    public static BandPowerQualityResult get_custom_band_powers_with_quality (double[][] data,
            List<Pair<Double, Double>> bands, int[] channels, int sampling_rate, boolean apply_filters,
            SignalQualityOptions options) throws BrainFlowError
    {
        int cols = quality_columns (data, channels, sampling_rate, options);
        if (bands == null || bands.isEmpty ())
        {
            throw new BrainFlowError ("Bands must contain frequency pairs", BrainFlowExitCode.INVALID_ARGUMENTS_ERROR.get_code ());
        }
        checked_product (channels.length, bands.size ());
        double[] starts = new double[bands.size ()];
        double[] stops = new double[bands.size ()];
        int i = 0;
        for (Pair<Double, Double> band : bands)
        {
            if (band == null || band.getLeft () == null || band.getRight () == null)
            {
                throw new BrainFlowError ("Bands must contain frequency pairs", BrainFlowExitCode.INVALID_ARGUMENTS_ERROR.get_code ());
            }
            starts[i] = band.getLeft ();
            stops[i] = band.getRight ();
            i++;
        }
        int[] flags = new int[channels.length];
        double[] measurements = new double[checked_product (channels.length, 4)];
        double[] avgs = new double[bands.size ()];
        double[] stddevs = new double[bands.size ()];
        int[] valid = new int[1];
        double[] selected = select_data (data, channels, cols);
        int ec = instance.get_custom_band_powers_with_quality_flat (selected, channels.length, cols, starts,
                stops, starts.length, sampling_rate, apply_filters ? 1 : 0, options.enable_clipping ? 1 : 0,
                options.lower_bound, options.upper_bound, options.max_clipped_percentage, options.flatline_tolerance,
                options.max_flatline_seconds, options.min_channels, avgs, stddevs, flags, measurements, valid);
        if (ec != BrainFlowExitCode.STATUS_OK.get_code ())
        {
            throw new BrainFlowError ("Failed to calculate quality-aware band powers", ec);
        }
        return new BandPowerQualityResult (channels, flags, measurements, options, valid[0], avgs, stddevs);
    }

    public static BandPowerQualityResult get_custom_band_powers_with_quality (double[][] data,
            List<Pair<Double, Double>> bands, int[] channels, int sampling_rate, boolean apply_filters)
            throws BrainFlowError
    {
        return get_custom_band_powers_with_quality (data, bands, channels, sampling_rate, apply_filters,
                new SignalQualityOptions ());
    }

    /** Calculate the five standard bands over whole accepted channels. */
    public static BandPowerQualityResult get_avg_band_powers_with_quality (double[][] data, int[] channels,
            int sampling_rate, boolean apply_filters, SignalQualityOptions options) throws BrainFlowError
    {
        return get_custom_band_powers_with_quality (data, STANDARD_BANDS, channels, sampling_rate, apply_filters, options);
    }

    public static BandPowerQualityResult get_avg_band_powers_with_quality (double[][] data, int[] channels,
            int sampling_rate, boolean apply_filters) throws BrainFlowError
    {
        return get_avg_band_powers_with_quality (data, channels, sampling_rate, apply_filters, new SignalQualityOptions ());
    }

    /**
     * Calculates ICA
     * 
     * @param data
     * @param num_components
     * @return
     * @throws BrainFlowError
     */
    public static List<double[][]> perform_ica (double[][] data, int num_components) throws BrainFlowError
    {
        if (data == null)
        {
            throw new BrainFlowError ("invalid args for perform_ica",
                    BrainFlowExitCode.INVALID_ARGUMENTS_ERROR.get_code ());
        }
        int[] channels = new int[data.length];
        for (int i = 0; i < channels.length; i++)
            channels[i] = i;
        return perform_ica (data, num_components, channels);
    }

    /**
     * calculates ICA
     * 
     * @param data
     * @param num_components
     * @param channels
     * @return
     * @throws BrainFlowError
     */
    public static List<double[][]> perform_ica (double[][] data, int num_components, int[] channels)
            throws BrainFlowError
    {
        int cols = selected_columns (data, channels);
        if (num_components < 2 || num_components > Math.min (channels.length, cols - 1))
        {
            throw new BrainFlowError ("invalid args for perform_ica",
                    BrainFlowExitCode.INVALID_ARGUMENTS_ERROR.get_code ());
        }
        double[] data_1d = new double[checked_product (channels.length, cols)];
        for (int i = 0; i < channels.length; i++)
        {
            System.arraycopy (data[channels[i]], 0, data_1d, i * cols, cols);
        }
        int channels_len = channels.length;
        double[] w = new double[checked_product (num_components, num_components)];
        double[] k = new double[checked_product (channels_len, num_components)];
        double[] a = new double[checked_product (num_components, channels_len)];
        double[] s = new double[checked_product (cols, num_components)];

        int ec = instance.perform_ica (data_1d, channels.length, cols, num_components, w, k, a, s);
        if (ec != BrainFlowExitCode.STATUS_OK.get_code ())
        {
            throw new BrainFlowError ("Failed to perform_ica", ec);
        }
        List<double[][]> res = new ArrayList<double[][]> ();
        double[][] w_mat = reshape_data_to_2d (num_components, num_components, w);
        double[][] k_mat = reshape_data_to_2d (num_components, channels_len, k);
        double[][] a_mat = reshape_data_to_2d (channels_len, num_components, a);
        double[][] s_mat = reshape_data_to_2d (num_components, cols, s);
        res.add (w_mat);
        res.add (k_mat);
        res.add (a_mat);
        res.add (s_mat);
        return res;
    }

    public static void rereference_channels (double[][] data, int[] channels, int[] reference_channels)
            throws BrainFlowError
    {
        if (data == null || data.length == 0 || data[0] == null || channels == null ||
                reference_channels == null)
        {
            throw new BrainFlowError ("invalid args for rereference_channels",
                    BrainFlowExitCode.INVALID_ARGUMENTS_ERROR.get_code ());
        }
        int cols = data[0].length;
        for (int i = 0; i < data.length; i++)
        {
            if (data[i] == null || data[i].length != cols)
            {
                throw new BrainFlowError ("invalid args for rereference_channels",
                        BrainFlowExitCode.INVALID_ARGUMENTS_ERROR.get_code ());
            }
        }
        int rows = data.length;
        double[] data_1d = new double[checked_product (rows, cols)];
        for (int i = 0; i < rows; i++)
        {
            System.arraycopy (data[i], 0, data_1d, i * cols, cols);
        }
        int ec = instance.rereference_channels (data_1d, rows, cols, channels, channels.length,
                reference_channels, reference_channels.length);
        if (ec != BrainFlowExitCode.STATUS_OK.get_code ())
        {
            throw new BrainFlowError ("Failed to rereference_channels", ec);
        }
        for (int i = 0; i < rows; i++)
        {
            System.arraycopy (data_1d, i * cols, data[i], 0, cols);
        }
    }

    /**
     * get PSD
     * 
     * @param data          data to process
     * @param start_pos     starting position to calc PSD
     * @param end_pos       end position to calc PSD, total_len must be even
     * @param sampling_rate sampling rate
     * @param window        window function
     * @return pair of ampl and freq arrays with len N / 2 + 1
     */
    public static Pair<double[], double[]> get_psd (double[] data, int start_pos, int end_pos, int sampling_rate,
            int window) throws BrainFlowError
    {
        if ((start_pos < 0) || (end_pos > data.length) || (start_pos >= end_pos))
        {
            throw new BrainFlowError ("invalid position arguments",
                    BrainFlowExitCode.INVALID_ARGUMENTS_ERROR.get_code ());
        }
        // I didnt find a way to pass an offset using pointers, copy array
        double[] data_to_process = Arrays.copyOfRange (data, start_pos, end_pos);
        int len = data_to_process.length;
        if (len % 2 == 1)
        {
            throw new BrainFlowError ("end_pos - start_pos must be even",
                    BrainFlowExitCode.INVALID_ARGUMENTS_ERROR.get_code ());
        }
        double[] ampls = new double[len / 2 + 1];
        double[] freqs = new double[len / 2 + 1];
        int ec = instance.get_psd (data_to_process, len, sampling_rate, window, ampls, freqs);
        if (ec != BrainFlowExitCode.STATUS_OK.get_code ())
        {
            throw new BrainFlowError ("Failed to get psd", ec);
        }
        Pair<double[], double[]> res = new MutablePair<double[], double[]> (ampls, freqs);
        return res;
    }

    /**
     * get PSD
     * 
     * @param data          data to process
     * @param start_pos     starting position to calc PSD
     * @param end_pos       end position to calc PSD, total_len must be even
     * @param sampling_rate sampling rate
     * @param window        window function
     * @return pair of ampl and freq arrays with len N / 2 + 1
     */
    public static Pair<double[], double[]> get_psd (double[] data, int start_pos, int end_pos, int sampling_rate,
            WindowOperations window) throws BrainFlowError
    {
        return get_psd (data, start_pos, end_pos, sampling_rate, window.get_code ());
    }

    /**
     * get PSD using Welch Method
     * 
     * @param data          data to process
     * @param nfft          size of FFT, must be even
     * @param overlap       overlap between FFT Windows, must be at least 0 and less than nfft
     * @param sampling_rate sampling rate
     * @param window        window function
     * @return pair of ampl and freq arrays
     */
    public static Pair<double[], double[]> get_psd_welch (double[] data, int nfft, int overlap, int sampling_rate,
            int window) throws BrainFlowError
    {
        if (nfft % 2 == 1)
        {
            throw new BrainFlowError ("nfft must be even", BrainFlowExitCode.INVALID_ARGUMENTS_ERROR.get_code ());
        }
        double[] ampls = new double[nfft / 2 + 1];
        double[] freqs = new double[nfft / 2 + 1];
        int ec = instance.get_psd_welch (data, data.length, nfft, overlap, sampling_rate, window, ampls, freqs);
        if (ec != BrainFlowExitCode.STATUS_OK.get_code ())
        {
            throw new BrainFlowError ("Failed to get_psd_welch", ec);
        }
        Pair<double[], double[]> res = new MutablePair<double[], double[]> (ampls, freqs);
        return res;
    }

    /**
     * get PSD using Welch Method
     * 
     * @param data          data to process
     * @param nfft          size of FFT, must be even
     * @param overlap       overlap between FFT Windows, must be at least 0 and less than nfft
     * @param sampling_rate sampling rate
     * @param window        window function
     * @return pair of ampl and freq arrays
     */
    public static Pair<double[], double[]> get_psd_welch (double[] data, int nfft, int overlap, int sampling_rate,
            WindowOperations window) throws BrainFlowError
    {
        return get_psd_welch (data, nfft, overlap, sampling_rate, window.get_code ());
    }

    /**
     * get band power
     * 
     * @param psd        PSD from get_psd or get_log_psd
     * @param freq_start lowest frequency of band
     * @param freq_end   highest frequency of band
     * @return band power
     */
    public static double get_band_power (Pair<double[], double[]> psd, double freq_start, double freq_end)
            throws BrainFlowError
    {
        if (psd == null || psd.getLeft () == null || psd.getRight () == null ||
                psd.getLeft ().length != psd.getRight ().length)
        {
            throw new BrainFlowError ("PSD amplitude and frequency lengths must match",
                    BrainFlowExitCode.INVALID_ARGUMENTS_ERROR.get_code ());
        }
        double[] res = new double[1];
        int ec = instance.get_band_power (psd.getLeft (), psd.getRight (), psd.getLeft ().length, freq_start, freq_end,
                res);
        if (ec != BrainFlowExitCode.STATUS_OK.get_code ())
        {
            throw new BrainFlowError ("Failed to get band power", ec);
        }
        return res[0];
    }

    /**
     * calculate nearest power of two
     */
    public static int get_nearest_power_of_two (int value) throws BrainFlowError
    {
        int[] power_of_two = new int[1];
        int ec = instance.get_nearest_power_of_two (value, power_of_two);
        if (ec != BrainFlowExitCode.STATUS_OK.get_code ())
        {
            throw new BrainFlowError ("Failed to calc nearest power of two", ec);
        }
        return power_of_two[0];
    }

    /**
     * write data to tsv file, in file data will be transposed
     */
    public static void write_file (double[][] data, String file_name, String file_mode) throws BrainFlowError
    {
        if (data.length == 0)
        {
            throw new BrainFlowError ("empty data array", BrainFlowExitCode.INVALID_ARGUMENTS_ERROR.get_code ());
        }
        double[] linear_data = reshape_data_to_1d (data.length, data[0].length, data);
        int ec = instance.write_file (linear_data, data.length, data[0].length, file_name, file_mode);
        if (ec != BrainFlowExitCode.STATUS_OK.get_code ())
        {
            throw new BrainFlowError ("Failed to write data to file", ec);
        }
    }

    /**
     * read data from file, transpose it back to original format
     */
    public static double[][] read_file (String file_name) throws BrainFlowError
    {
        int[] num_elements = new int[1];
        int ec = instance.get_num_elements_in_file (file_name, num_elements);
        if (ec != BrainFlowExitCode.STATUS_OK.get_code ())
        {
            throw new BrainFlowError ("Failed to determine number of elements in a file", ec);
        }
        double[] data_arr = new double[num_elements[0]];
        int[] num_rows = new int[1];
        int[] num_cols = new int[1];
        ec = instance.read_file (data_arr, num_rows, num_cols, file_name, num_elements[0]);
        if (ec != BrainFlowExitCode.STATUS_OK.get_code ())
        {
            throw new BrainFlowError ("Failed to read data to file", ec);
        }
        return reshape_data_to_2d (num_rows[0], num_cols[0], data_arr);
    }

    /**
     * calculate activity index from 3-axis accelerometer data using Bai et al. (2016) formulation
     */
    public static double[] get_activity_index (double[] accel_x, double[] accel_y, double[] accel_z, int sampling_rate, int period,
            double noise_var_x, double noise_var_y, double noise_var_z) throws BrainFlowError
    {
        if (accel_x == null || accel_y == null || accel_z == null)
        {
            throw new BrainFlowError ("Null pointer passed", BrainFlowExitCode.INVALID_ARGUMENTS_ERROR.get_code ());
        }
        if ((accel_x.length != accel_y.length) || (accel_x.length != accel_z.length))
        {
            throw new BrainFlowError ("Array lengths do not match", BrainFlowExitCode.INVALID_ARGUMENTS_ERROR.get_code ());
        }
        if (accel_x.length == 0)
        {
            throw new BrainFlowError ("Input arrays must not be empty", BrainFlowExitCode.INVALID_ARGUMENTS_ERROR.get_code ());
        }
        if (sampling_rate <= 0 || accel_x.length < sampling_rate)
        {
            throw new BrainFlowError ("Invalid sampling rate or data length shorter than 1 second", BrainFlowExitCode.INVALID_ARGUMENTS_ERROR.get_code ());
        }
        if (period <= 0)
        {
            period = accel_x.length - (accel_x.length % sampling_rate);
        }
        if (period < sampling_rate || accel_x.length < period || (period % sampling_rate != 0))
        {
            throw new BrainFlowError ("Invalid period or data length is shorter than period", BrainFlowExitCode.INVALID_ARGUMENTS_ERROR.get_code ());
        }
        if (noise_var_x < 0 || noise_var_y < 0 || noise_var_z < 0)
        {
            throw new BrainFlowError ("Noise variances must be non-negative", BrainFlowExitCode.INVALID_ARGUMENTS_ERROR.get_code ());
        }
        int num_epochs = accel_x.length / period;
        if (num_epochs == 0)
        {
            throw new BrainFlowError ("Data length is shorter than period", BrainFlowExitCode.INVALID_ARGUMENTS_ERROR.get_code ());
        }
        double[] output = new double[num_epochs];
        int ec = instance.get_activity_index (accel_x, accel_y, accel_z, accel_x.length, sampling_rate, period,
                noise_var_x, noise_var_y, noise_var_z, output);
        if (ec != BrainFlowExitCode.STATUS_OK.get_code ())
        {
            throw new BrainFlowError ("Failed to calculate activity index", ec);
        }
        return output;
    }

    public static double[] get_activity_index (double[] accel_x, double[] accel_y, double[] accel_z, int sampling_rate, int period)
            throws BrainFlowError
    {
        return get_activity_index (accel_x, accel_y, accel_z, sampling_rate, period, 0.0, 0.0, 0.0);
    }

    public static double[] get_activity_index (double[] accel_x, double[] accel_y, double[] accel_z, int sampling_rate)
            throws BrainFlowError
    {
        return get_activity_index (accel_x, accel_y, accel_z, sampling_rate, 0, 0.0, 0.0, 0.0);
    }

    public static double[] reshape_data_to_1d (int num_rows, int num_cols, double[][] buf)
    {
        double[] output_buf = new double[num_rows * num_cols];
        for (int i = 0; i < num_cols; i++)
        {
            for (int j = 0; j < num_rows; j++)
            {
                output_buf[j * num_cols + i] = buf[j][i];
            }
        }
        return output_buf;
    }

    public static double[][] reshape_data_to_2d (int num_rows, int num_cols, double[] linear_buffer)
    {
        double[][] result = new double[num_rows][];
        for (int i = 0; i < num_rows; i++)
        {
            result[i] = Arrays.copyOfRange (linear_buffer, (i * num_cols), (i + 1) * num_cols);
        }
        return result;
    }

}
