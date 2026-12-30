#pragma once

#include <cstdint>

// C ABI used by this driver, from BrainbitLLC/neurosdk2-cpp at c10abc74 (include/).
// Keep the SDK 2 types separate from the original BrainBit and Callibri SDK.
namespace neurosdk2
{
    struct SensorScanner;
    struct Sensor;

    struct OpStatus
    {
        uint8_t Success;
        uint32_t Error;
        char ErrorMsg[512];
    };

    enum SensorFamily : uint8_t
    {
        SensorLEBrainBit2 = 18,
        SensorLEBrainBitFlex = 20
    };

    struct SensorInfo
    {
        SensorFamily SensFamily;
        uint8_t SensModel;
        char Name[256];
        char Address[128];
        char SerialNumber[128];
        uint8_t PairingRequired;
        int16_t RSSI;
    };

    enum SensorCommand : int8_t
    {
        CommandStartSignal,
        CommandStopSignal,
        CommandStartResist,
        CommandStopResist
    };

    struct SignalChannelsData
    {
        uint32_t PackNum;
        uint8_t Marker;
        uint32_t SzSamples;
        double *Samples;
    };

    struct ResistRefChannelsData
    {
        uint32_t PackNum;
        uint32_t SzSamples;
        uint32_t SzReferents;
        double *Samples;
        double *Referents;
    };

    using SignalCallback = void (*) (Sensor *, SignalChannelsData *, int32_t, void *);
    using ResistCallback = void (*) (Sensor *, ResistRefChannelsData *, int32_t, void *);
    using BatteryCallback = void (*) (Sensor *, int32_t, void *);

    struct Api
    {
        SensorScanner *(*createScanner) (SensorFamily *, int32_t, OpStatus *);
        void (*freeScanner) (SensorScanner *);
        uint8_t (*startScanner) (SensorScanner *, OpStatus *, int);
        uint8_t (*stopScanner) (SensorScanner *, OpStatus *);
        uint8_t (*sensorsScanner) (SensorScanner *, SensorInfo *, int32_t *, OpStatus *);
        Sensor *(*createSensor) (SensorScanner *, SensorInfo, OpStatus *);
        void (*freeSensor) (Sensor *);
        uint8_t (*disconnectSensor) (Sensor *, OpStatus *);
        int32_t (*getChannelsCountSensor) (Sensor *);
        uint8_t (*execCommandSensor) (Sensor *, SensorCommand, OpStatus *);
        uint8_t (*addSignalCallbackBrainBit2) (
            Sensor *, SignalCallback, void **, void *, OpStatus *);
        void (*removeSignalCallbackBrainBit2) (void *);
        uint8_t (*addResistCallbackBrainBit2) (
            Sensor *, ResistCallback, void **, void *, OpStatus *);
        void (*removeResistCallbackBrainBit2) (void *);
        uint8_t (*addBatteryCallback) (Sensor *, BatteryCallback, void **, void *, OpStatus *);
        void (*removeBatteryCallback) (void *);
        uint8_t (*readBattPowerSensor) (Sensor *, int32_t *, OpStatus *);
    };
}
