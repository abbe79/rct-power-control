#pragma once

#include "RctTypes.h"
#include <QByteArray>
#include <QVariant>
#include <QVector>
#include <optional>

namespace rct {

constexpr quint8 kStartToken = 0x2B;  // '+'
constexpr quint8 kEscapeToken = 0x2D; // '-'

enum class Command : quint8 {
    Read = 0x01,
    Write = 0x02,
    LongWrite = 0x03,
    Response = 0x05,
    LongResponse = 0x06,
    ReadPeriodically = 0x08,
};

struct DecodedFrame {
    quint8 command = 0;
    quint32 oid = 0;
    QByteArray payload;
    bool crcOk = false;
};

class FrameParser {
public:
    void reset();
    // Feeds bytes; returns complete frames decoded from the stream.
    QVector<DecodedFrame> feed(const QByteArray& chunk);

private:
    enum class State {
        WaitStart,
        ReadCommand,
        ReadLengthHi,
        ReadLengthLo,
        ReadBody,
        ReadCrcHi,
        ReadCrcLo,
    };

    State m_state = State::WaitStart;
    bool m_escaping = false;
    bool m_isLong = false;
    quint8 m_command = 0;
    quint16 m_length = 0;
    QByteArray m_body;
    QByteArray m_crcInput;
    quint16 m_receivedCrc = 0;
};

class RctProtocol {
public:
    static quint16 crc16(const QByteArray& data);

    static QByteArray makeReadFrame(quint32 oid);
    static QByteArray makeWriteFrame(quint32 oid, const QByteArray& payload, bool longWrite = false);
    static QByteArray makeResponseFrame(quint32 oid, const QByteArray& payload, bool longResponse = false);

    // Proxy classification helpers
    static bool isReadOnlyAllowedWriteOid(quint32 oid);
    static bool isSlowCacheOid(quint32 oid);

    // Encode user value into big-endian RCT wire payload
    static std::optional<QByteArray> encodeValue(RctDataType type, const QVariant& value);

    // Binary 24-byte schedule slot helpers (power_mng.schedule[0..9])
    static bool isScheduleOid(quint32 oid);
    static int scheduleSlotIndex(quint32 oid);
    static quint32 scheduleOidForSlot(int index);
    static ScheduleSlot decodeScheduleSlot(int index, const QByteArray& raw);
    static QByteArray encodeScheduleSlot(const ScheduleSlot& slot);
    static QString scheduleModeLabel(ScheduleMode mode);
    static QString formatWeekdayMask(quint8 mask, bool useWeekdays);
    static QString formatScheduleSlot(const ScheduleSlot& slot);

    // Decode wire payload into QVariant + formatted text
    static QVariant decodeScalar(RctDataType type, const QByteArray& payload, bool* ok = nullptr);
    static QString formatValue(const RctOidInfo& info, const QVariant& value);

    // Specialized decoders
    static QVector<CellLiveSample> decodeBatteryModuleStatus(const QByteArray& payload);
    static QVector<double> decodeBatteryModuleResistance(const QByteArray& payload);
    static QVector<TimeseriesPoint> decodeTimeseries(const QByteArray& payload);
    static QVector<EventLogEntry> decodeEventTable(const QByteArray& payload);
    // Adds a page of older entries (newest first) and drops the ones already present.
    static QVector<EventLogEntry> mergeEventLog(const QVector<EventLogEntry>& entries, const QVector<EventLogEntry>& older);

    // Human-readable helpers
    static bool isIslandOperation(int islandFlag); // prim_sm.island_flag
    static QString inverterStateLabel(int code);
    static QString batteryStatusLabel(int bitfield);
    static QString socStrategyLabel(int code);
    static QString eventTypeLabel(quint32 entryType);
    static QString eventElement2Label(const EventLogEntry& e);
    static QVector<FaultItem> decodeFaults(quint32 f0, quint32 f1, quint32 f2, quint32 f3);
};

} // namespace rct
