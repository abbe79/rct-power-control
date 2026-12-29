#include "RctProtocol.h"
#include "RctRegistryData.h"

#include <QDateTime>
#include <QSet>
#include <QTimeZone>
#include <QtEndian>
#include <cstring>

namespace rct {

quint16 RctProtocol::crc16(const QByteArray& data) {
    QByteArray buf = data;
    if ((buf.size() & 1) != 0) {
        buf.append('\0');
    }
    quint16 crc = 0xFFFF;
    for (unsigned char b : buf) {
        crc ^= static_cast<quint16>(b) << 8;
        for (int bit = 0; bit < 8; ++bit) {
            if ((crc & 0x8000) != 0) {
                crc = static_cast<quint16>((crc << 1) ^ 0x1021);
            } else {
                crc = static_cast<quint16>(crc << 1);
            }
        }
    }
    return crc;
}

static QByteArray escapeAndWrap(const QByteArray& rawWithCrc) {
    QByteArray out;
    out.reserve(rawWithCrc.size() + 8);
    out.append(static_cast<char>(kStartToken));
    for (unsigned char b : rawWithCrc) {
        if (b == kStartToken || b == kEscapeToken) {
            out.append(static_cast<char>(kEscapeToken));
        }
        out.append(static_cast<char>(b));
    }
    return out;
}

QByteArray RctProtocol::makeReadFrame(quint32 oid) {
    QByteArray raw;
    raw.reserve(8);
    raw.append(static_cast<char>(Command::Read));
    raw.append(static_cast<char>(0x04));
    raw.append(static_cast<char>((oid >> 24) & 0xFF));
    raw.append(static_cast<char>((oid >> 16) & 0xFF));
    raw.append(static_cast<char>((oid >> 8) & 0xFF));
    raw.append(static_cast<char>(oid & 0xFF));

    const quint16 crc = crc16(raw);
    raw.append(static_cast<char>((crc >> 8) & 0xFF));
    raw.append(static_cast<char>(crc & 0xFF));
    return escapeAndWrap(raw);
}

QByteArray RctProtocol::makeWriteFrame(quint32 oid, const QByteArray& payload, bool longWrite) {
    const int totalLen = 4 + payload.size();
    const bool useLong = longWrite || totalLen > 255;

    QByteArray raw;
    raw.reserve(8 + payload.size());
    raw.append(static_cast<char>(useLong ? Command::LongWrite : Command::Write));
    if (useLong) {
        raw.append(static_cast<char>((totalLen >> 8) & 0xFF));
        raw.append(static_cast<char>(totalLen & 0xFF));
    } else {
        raw.append(static_cast<char>(totalLen & 0xFF));
    }
    raw.append(static_cast<char>((oid >> 24) & 0xFF));
    raw.append(static_cast<char>((oid >> 16) & 0xFF));
    raw.append(static_cast<char>((oid >> 8) & 0xFF));
    raw.append(static_cast<char>(oid & 0xFF));
    raw.append(payload);

    const quint16 crc = crc16(raw);
    raw.append(static_cast<char>((crc >> 8) & 0xFF));
    raw.append(static_cast<char>(crc & 0xFF));
    return escapeAndWrap(raw);
}

QByteArray RctProtocol::makeResponseFrame(quint32 oid, const QByteArray& payload, bool longResponse) {
    const int totalLen = 4 + payload.size();
    const bool useLong = longResponse || totalLen > 255;

    QByteArray raw;
    raw.reserve(8 + payload.size());
    raw.append(static_cast<char>(useLong ? Command::LongResponse : Command::Response));
    if (useLong) {
        raw.append(static_cast<char>((totalLen >> 8) & 0xFF));
        raw.append(static_cast<char>(totalLen & 0xFF));
    } else {
        raw.append(static_cast<char>(totalLen & 0xFF));
    }
    raw.append(static_cast<char>((oid >> 24) & 0xFF));
    raw.append(static_cast<char>((oid >> 16) & 0xFF));
    raw.append(static_cast<char>((oid >> 8) & 0xFF));
    raw.append(static_cast<char>(oid & 0xFF));
    raw.append(payload);

    const quint16 crc = crc16(raw);
    raw.append(static_cast<char>((crc >> 8) & 0xFF));
    raw.append(static_cast<char>(crc & 0xFF));
    return escapeAndWrap(raw);
}

bool RctProtocol::isReadOnlyAllowedWriteOid(quint32 oid) {
    const RctOidInfo* info = findOidById(oid);
    if (!info) return false;
    // RCT uses WRITE commands to query logger.* timeseries and event log tables.
    return info->responseType == RctDataType::Timeseries ||
           info->responseType == RctDataType::EventTable;
}

bool RctProtocol::isSlowCacheOid(quint32 oid) {
    static const QSet<quint32> kSlowOids = {
        0xEBC62737u, 0x7924ABD9u, 0xDDD1C2D0u, 0xBF9B6042u, // device name, SN, SW versions
        0x16A1F844u, 0x9D785E8Cu,                           // BMS SN & SW
        0xFBF6D834u, 0x99396810u, 0x73489528u, 0x257B7612u, 0x4E699086u, 0x162491E8u, // module SNs
        0xA6C4FD4Au, 0x0CFA8BC4u, 0x5BA122A5u, 0x89B25F4Bu, 0x5A9EEFF0u, 0x2A30A97Eu, // stack cycles
        0x6388556Cu, 0xA54C4685u, 0xC8BA1729u, 0x086C75B0u, 0xA40906BFu, 0xEEA3F59Bu, // stack SW
        0x81AE960Bu, 0x7AB9B045u, 0xAF64D0FEu, 0xBD55D796u, 0xFC724A9Eu, 0x68EEFD3Du, // DC energy totals
        0x10970E9Du, 0xC0CC81B6u, 0xB1EF67CEu,                                        // AC energy totals
        0xF0BE6429u, 0xC7D3B479u, 0xEFF4B537u,                                        // load energy totals
        0x126ABC86u, 0xDE17F021u, 0x62FBE7DCu,                                        // grid load totals
        0x65B624ABu, 0x26EFFC2Fu, 0x44D4C533u,                                        // grid feed totals
        0x46892579u, 0x96E32D11u,                                                     // flash wear
    };
    if (kSlowOids.contains(oid)) return true;
    const RctOidInfo* info = findOidById(oid);
    if (!info) return false;
    return info->group == QStringLiteral("WIFI") ||
           info->group == QStringLiteral("DISPLAY_STRUCT") ||
           info->name.startsWith(QStringLiteral("power_mng.schedule["));
}

void FrameParser::reset() {
    m_state = State::WaitStart;
    m_escaping = false;
    m_isLong = false;
    m_command = 0;
    m_length = 0;
    m_body.clear();
    m_crcInput.clear();
    m_receivedCrc = 0;
}

QVector<DecodedFrame> FrameParser::feed(const QByteArray& chunk) {
    QVector<DecodedFrame> frames;
    for (unsigned char b : chunk) {
        if (m_state == State::WaitStart) {
            if (m_escaping) {
                m_escaping = false;
                continue;
            }
            if (b == kEscapeToken) {
                m_escaping = true;
                continue;
            }
            if (b == kStartToken) {
                m_state = State::ReadCommand;
                m_body.clear();
                m_crcInput.clear();
                m_length = 0;
                m_isLong = false;
            }
            continue;
        }

        // Inside frame: handle escape sequences
        if (!m_escaping && b == kEscapeToken) {
            m_escaping = true;
            continue;
        }
        if (!m_escaping && b == kStartToken) {
            // Unescaped start token resyncs a new frame immediately
            m_state = State::ReadCommand;
            m_body.clear();
            m_crcInput.clear();
            m_length = 0;
            m_isLong = false;
            continue;
        }
        m_escaping = false;

        switch (m_state) {
        case State::WaitStart:
            break;
        case State::ReadCommand:
            m_command = b;
            m_crcInput.append(static_cast<char>(b));
            m_isLong = (b == static_cast<quint8>(Command::LongWrite) || b == static_cast<quint8>(Command::LongResponse));
            m_state = m_isLong ? State::ReadLengthHi : State::ReadLengthLo;
            break;
        case State::ReadLengthHi:
            m_length = static_cast<quint16>(b) << 8;
            m_crcInput.append(static_cast<char>(b));
            m_state = State::ReadLengthLo;
            break;
        case State::ReadLengthLo:
            m_length = static_cast<quint16>(m_length | b);
            m_crcInput.append(static_cast<char>(b));
            if (m_length < 4 || m_length > 16384) {
                reset();
            } else {
                m_body.reserve(m_length);
                m_state = State::ReadBody;
            }
            break;
        case State::ReadBody:
            m_body.append(static_cast<char>(b));
            m_crcInput.append(static_cast<char>(b));
            if (m_body.size() >= m_length) {
                m_state = State::ReadCrcHi;
            }
            break;
        case State::ReadCrcHi:
            m_receivedCrc = static_cast<quint16>(b) << 8;
            m_state = State::ReadCrcLo;
            break;
        case State::ReadCrcLo: {
            m_receivedCrc = static_cast<quint16>(m_receivedCrc | b);
            const quint16 expected = RctProtocol::crc16(m_crcInput);
            DecodedFrame frame;
            frame.command = m_command;
            frame.oid = qFromBigEndian<quint32>(reinterpret_cast<const uchar*>(m_body.constData()));
            frame.payload = m_body.mid(4);
            frame.crcOk = (m_receivedCrc == expected);
            frames.append(frame);
            reset();
            break;
        }
        }
    }
    return frames;
}

std::optional<QByteArray> RctProtocol::encodeValue(RctDataType type, const QVariant& value) {
    QByteArray out;
    bool ok = false;
    switch (type) {
    case RctDataType::Bool: {
        out.append(static_cast<char>(value.toBool() ? 1 : 0));
        return out;
    }
    case RctDataType::UInt8:
    case RctDataType::Enum: {
        const quint32 v = value.toUInt(&ok);
        if (!ok || v > 255) return std::nullopt;
        out.append(static_cast<char>(v & 0xFF));
        return out;
    }
    case RctDataType::Int8: {
        const int v = value.toInt(&ok);
        if (!ok || v < -128 || v > 127) return std::nullopt;
        out.append(static_cast<char>(static_cast<qint8>(v)));
        return out;
    }
    case RctDataType::UInt16: {
        const quint32 v = value.toUInt(&ok);
        if (!ok || v > 65535) return std::nullopt;
        quint16 be = qToBigEndian<quint16>(static_cast<quint16>(v));
        out.append(reinterpret_cast<const char*>(&be), 2);
        return out;
    }
    case RctDataType::Int16: {
        const int v = value.toInt(&ok);
        if (!ok || v < -32768 || v > 32767) return std::nullopt;
        qint16 be = qToBigEndian<qint16>(static_cast<qint16>(v));
        out.append(reinterpret_cast<const char*>(&be), 2);
        return out;
    }
    case RctDataType::UInt32: {
        const qulonglong v = value.toULongLong(&ok);
        if (!ok || v > 0xFFFFFFFFULL) return std::nullopt;
        quint32 be = qToBigEndian<quint32>(static_cast<quint32>(v));
        out.append(reinterpret_cast<const char*>(&be), 4);
        return out;
    }
    case RctDataType::Int32: {
        const qint64 v = value.toLongLong(&ok);
        if (!ok) return std::nullopt;
        qint32 be = qToBigEndian<qint32>(static_cast<qint32>(v));
        out.append(reinterpret_cast<const char*>(&be), 4);
        return out;
    }
    case RctDataType::Float: {
        const float f = value.toFloat(&ok);
        if (!ok) return std::nullopt;
        quint32 bits = 0;
        std::memcpy(&bits, &f, 4);
        quint32 be = qToBigEndian<quint32>(bits);
        out.append(reinterpret_cast<const char*>(&be), 4);
        return out;
    }
    case RctDataType::String: {
        if (value.metaType().id() == QMetaType::QByteArray) {
            return value.toByteArray();
        }
        const QString s = value.toString();
        if (s.startsWith(QStringLiteral("hex:"))) {
            return QByteArray::fromHex(s.mid(4).toLatin1());
        }
        return s.toUtf8();
    }
    default:
        return std::nullopt;
    }
}

QVariant RctProtocol::decodeScalar(RctDataType type, const QByteArray& payload, bool* ok) {
    if (ok) *ok = false;
    const auto* raw = reinterpret_cast<const uchar*>(payload.constData());
    switch (type) {
    case RctDataType::Bool:
        if (payload.size() < 1) return {};
        if (ok) *ok = true;
        return payload[0] != 0;
    case RctDataType::UInt8:
    case RctDataType::Enum:
        if (payload.size() < 1) return {};
        if (ok) *ok = true;
        return static_cast<int>(raw[0]);
    case RctDataType::Int8:
        if (payload.size() < 1) return {};
        if (ok) *ok = true;
        return static_cast<int>(static_cast<qint8>(payload[0]));
    case RctDataType::UInt16:
        if (payload.size() < 2) return {};
        if (ok) *ok = true;
        return static_cast<int>(qFromBigEndian<quint16>(raw));
    case RctDataType::Int16:
        if (payload.size() < 2) return {};
        if (ok) *ok = true;
        return static_cast<int>(qFromBigEndian<qint16>(raw));
    case RctDataType::UInt32:
        if (payload.size() < 4) return {};
        if (ok) *ok = true;
        return QVariant::fromValue<quint32>(qFromBigEndian<quint32>(raw));
    case RctDataType::Int32:
        if (payload.size() < 4) return {};
        if (ok) *ok = true;
        return static_cast<int>(qFromBigEndian<qint32>(raw));
    case RctDataType::Float: {
        if (payload.size() < 4) return {};
        quint32 bits = qFromBigEndian<quint32>(raw);
        float f = 0.0f;
        std::memcpy(&f, &bits, 4);
        if (ok) *ok = true;
        return static_cast<double>(f);
    }
    case RctDataType::String: {
        int nul = payload.indexOf('\0');
        QByteArray slice = (nul >= 0) ? payload.left(nul) : payload;
        if (ok) *ok = true;
        return QString::fromUtf8(slice).trimmed();
    }
    default:
        if (ok) *ok = true;
        return QString::fromLatin1(payload.toHex(' '));
    }
}

QString RctProtocol::formatValue(const RctOidInfo& info, const QVariant& value) {
    if (!value.isValid()) return QStringLiteral("—");
    if (isScheduleOid(info.id)) {
        QByteArray raw;
        if (value.metaType().id() == QMetaType::QByteArray) {
            raw = value.toByteArray();
        } else {
            const QString s = value.toString();
            if (s.startsWith(QStringLiteral("hex:"))) {
                raw = QByteArray::fromHex(s.mid(4).toLatin1());
            } else {
                raw = s.toLatin1();
            }
        }
        return formatScheduleSlot(decodeScheduleSlot(scheduleSlotIndex(info.id), raw));
    }
    if (info.responseType == RctDataType::Bool) {
        return value.toBool() ? QStringLiteral("true") : QStringLiteral("false");
    }
    if (!info.enumMap.isEmpty()) {
        int code = value.toInt();
        if (info.enumMap.contains(code)) {
            return QStringLiteral("%1 (%2)").arg(info.enumMap.value(code)).arg(code);
        }
    }
    if (info.responseType == RctDataType::Float) {
        double v = value.toDouble();
        if (info.unit == QStringLiteral("%")) {
            return QStringLiteral("%1 %").arg(v * 100.0, 0, 'f', 1);
        }
        QString num = QString::number(v, 'f', 3);
        while (num.contains('.') && (num.endsWith('0') || num.endsWith('.'))) {
            num.chop(1);
        }
        return info.unit.isEmpty() ? num : QStringLiteral("%1 %2").arg(num, info.unit);
    }
    QString s = value.toString();
    return info.unit.isEmpty() ? s : QStringLiteral("%1 %2").arg(s, info.unit);
}

namespace {
constexpr quint32 kScheduleOids[10] = {
    0x011F41DBu, 0xE24B00BDu, 0x15AB1A61u, 0x6599E3D3u, 0x592B13DFu,
    0x9A33F9B7u, 0x40B07CA4u, 0xF52C0B50u, 0x47A1DACAu, 0x7AF0AD03u,
};
} // namespace

bool RctProtocol::isScheduleOid(quint32 oid) {
    return scheduleSlotIndex(oid) >= 0;
}

int RctProtocol::scheduleSlotIndex(quint32 oid) {
    for (int i = 0; i < 10; ++i) {
        if (kScheduleOids[i] == oid) return i;
    }
    return -1;
}

quint32 RctProtocol::scheduleOidForSlot(int index) {
    return (index >= 0 && index < 10) ? kScheduleOids[index] : 0u;
}

ScheduleSlot RctProtocol::decodeScheduleSlot(int index, const QByteArray& raw) {
    ScheduleSlot s;
    s.index = index;
    s.rawBytes = raw;
    if (raw.size() < 12) {
        s.valid = false;
        return s;
    }
    const auto* ptr = reinterpret_cast<const uchar*>(raw.constData());
    const quint32 flags = qFromLittleEndian<quint32>(ptr);
    const quint32 secOfDay = qFromLittleEndian<quint32>(ptr + 4);
    const quint32 valBits = qFromLittleEndian<quint32>(ptr + 8);
    float valF = 0.0f;
    std::memcpy(&valF, &valBits, 4);

    s.valid = (flags & 0x1000u) != 0;
    s.enabled = (flags & 0x0001u) != 0;
    const quint32 rawMode = (flags >> 1) & 0x07u;
    s.mode = static_cast<ScheduleMode>(qMin<quint32>(rawMode, 3u));
    s.useWeekdays = (flags & 0x0010u) != 0;
    s.weekdayMask = static_cast<quint8>((flags >> 5) & 0x7Fu);
    s.timeOfDaySec = secOfDay % 86400u;
    s.paramValue = valF;
    return s;
}

QByteArray RctProtocol::encodeScheduleSlot(const ScheduleSlot& slot) {
    QByteArray out(24, '\0');
    if (!slot.valid) {
        return out;
    }
    quint32 flags = 0x1000u; // Bit 12: valid / present
    if (slot.enabled) flags |= 0x0001u;
    const quint32 modeBits = static_cast<quint32>(qMin<int>(static_cast<int>(slot.mode), 3));
    flags |= (modeBits << 1) & 0x000Eu;
    if (slot.useWeekdays) flags |= 0x0010u;
    flags |= (static_cast<quint32>(slot.weekdayMask & 0x7Fu) << 5);

    const quint32 secOfDay = slot.timeOfDaySec % 86400u;
    const float param = (slot.mode == ScheduleMode::Internal) ? 0.0f : slot.paramValue;
    quint32 valBits = 0;
    std::memcpy(&valBits, &param, 4);

    auto* dst = reinterpret_cast<uchar*>(out.data());
    qToLittleEndian<quint32>(flags, dst);
    qToLittleEndian<quint32>(secOfDay, dst + 4);
    qToLittleEndian<quint32>(valBits, dst + 8);
    return out;
}

QString RctProtocol::scheduleModeLabel(ScheduleMode mode) {
    switch (mode) {
    case ScheduleMode::Charge:    return QStringLiteral("Laden");
    case ScheduleMode::Discharge: return QStringLiteral("Entladen");
    case ScheduleMode::SocTarget: return QStringLiteral("SOC Ziel");
    case ScheduleMode::Internal:  return QStringLiteral("Intern");
    }
    return QStringLiteral("Unbekannt");
}

QString RctProtocol::formatWeekdayMask(quint8 mask, bool useWeekdays) {
    if (!useWeekdays) return QStringLiteral("Täglich (ohne Auswahl)");
    const quint8 m = mask & 0x7Fu;
    if (m == 0x7Fu) return QStringLiteral("Mo–So");
    if (m == 0x1Fu) return QStringLiteral("Mo–Fr");
    if (m == 0x60u) return QStringLiteral("Sa–So");
    if (m == 0x00u) return QStringLiteral("Keine Tage");
    static const char* kDays[7] = {"Mo", "Di", "Mi", "Do", "Fr", "Sa", "So"};
    QStringList parts;
    for (int d = 0; d < 7; ++d) {
        if (m & (1u << d)) parts.append(QLatin1String(kDays[d]));
    }
    return parts.join(QStringLiteral(", "));
}

QString RctProtocol::formatScheduleSlot(const ScheduleSlot& slot) {
    if (!slot.valid) return QStringLiteral("Leer / Gelöscht");
    const quint32 hh = (slot.timeOfDaySec / 3600u) % 24u;
    const quint32 mm = (slot.timeOfDaySec % 3600u) / 60u;
    const QString timeStr = QStringLiteral("%1:%2").arg(hh, 2, 10, QLatin1Char('0')).arg(mm, 2, 10, QLatin1Char('0'));

    QString modeStr = scheduleModeLabel(slot.mode);
    if (slot.mode == ScheduleMode::Charge || slot.mode == ScheduleMode::Discharge) {
        modeStr += QStringLiteral(" (%1 W)").arg(slot.paramValue, 0, 'f', 0);
    } else if (slot.mode == ScheduleMode::SocTarget) {
        modeStr += QStringLiteral(" (%1 %)").arg(slot.paramValue * 100.0f, 0, 'f', 0);
    }
    QString text = QStringLiteral("%1 · %2 · %3").arg(timeStr, modeStr, formatWeekdayMask(slot.weekdayMask, slot.useWeekdays));
    if (!slot.enabled) {
        text += QStringLiteral(" (pausiert)");
    }
    return text;
}

QVector<CellLiveSample> RctProtocol::decodeBatteryModuleStatus(const QByteArray& payload) {
    QVector<CellLiveSample> cells;
    constexpr int kCells = 24;
    if (payload.size() < kCells * 4) return cells;
    cells.reserve(kCells);
    const auto* raw = reinterpret_cast<const uchar*>(payload.constData());
    for (int i = 0; i < kCells; ++i) {
        const int off = i * 4;
        CellLiveSample c;
        c.cellIndex = i;
        c.tempC = static_cast<int>(static_cast<qint8>(raw[off]));
        c.voltageMv = static_cast<int>(raw[off + 1]) | (static_cast<int>(raw[off + 2]) << 8);
        c.status = static_cast<int>(raw[off + 3]);
        cells.append(c);
    }
    return cells;
}

QVector<double> RctProtocol::decodeBatteryModuleResistance(const QByteArray& payload) {
    QVector<double> res;
    constexpr int kCells = 24;
    if (payload.size() < kCells * 4) return res;
    res.reserve(kCells);
    const auto* raw = reinterpret_cast<const uchar*>(payload.constData());
    for (int i = 0; i < kCells; ++i) {
        const quint16 rawVal = qFromBigEndian<quint16>(raw + i * 4);
        res.append(static_cast<double>(rawVal) / 256.0);
    }
    return res;
}

QVector<TimeseriesPoint> RctProtocol::decodeTimeseries(const QByteArray& payload) {
    QVector<TimeseriesPoint> pts;
    if (payload.size() < 12 || ((payload.size() - 4) % 8) != 0) return pts;
    const auto* raw = reinterpret_cast<const uchar*>(payload.constData());
    const int count = (payload.size() - 4) / 8;
    pts.reserve(count);
    for (int i = 0; i < count; ++i) {
        const int off = 4 + i * 8;
        const quint32 ts = qFromBigEndian<quint32>(raw + off);
        const quint32 bits = qFromBigEndian<quint32>(raw + off + 4);
        float val = 0.0f;
        std::memcpy(&val, &bits, 4);
        if (ts > 0) {
            pts.append(TimeseriesPoint{static_cast<qint64>(ts), val});
        }
    }
    std::sort(pts.begin(), pts.end(), [](const TimeseriesPoint& a, const TimeseriesPoint& b) {
        return a.epochSec < b.epochSec;
    });
    return pts;
}

QVector<EventLogEntry> RctProtocol::decodeEventTable(const QByteArray& payload) {
    QVector<EventLogEntry> entries;
    if (payload.size() < 24 || ((payload.size() - 4) % 20) != 0) return entries;
    const auto* raw = reinterpret_cast<const uchar*>(payload.constData());
    const int count = (payload.size() - 4) / 20;
    entries.reserve(count);
    for (int i = 0; i < count; ++i) {
        const int off = 4 + i * 20;
        EventLogEntry e;
        e.entryType = qFromBigEndian<quint32>(raw + off);
        e.timestampSec = static_cast<qint64>(qFromBigEndian<quint32>(raw + off + 4));
        e.elem2 = qFromBigEndian<quint32>(raw + off + 8);
        e.elem3 = qFromBigEndian<quint32>(raw + off + 12);
        e.elem4 = qFromBigEndian<quint32>(raw + off + 16);
        if (e.timestampSec > 0) {
            entries.append(e);
        }
    }
    // stable: the start and the end entry of a fault share one timestamp
    std::stable_sort(entries.begin(), entries.end(), [](const EventLogEntry& a, const EventLogEntry& b) {
        return a.timestampSec > b.timestampSec;
    });
    return entries;
}

QVector<EventLogEntry> RctProtocol::mergeEventLog(const QVector<EventLogEntry>& entries, const QVector<EventLogEntry>& older) {
    QVector<EventLogEntry> merged = entries;
    for (const auto& e : older) {
        if (!entries.contains(e)) merged.append(e);
    }
    std::stable_sort(merged.begin(), merged.end(), [](const EventLogEntry& a, const EventLogEntry& b) {
        return a.timestampSec > b.timestampSec;
    });
    return merged;
}

bool RctProtocol::isIslandOperation(int islandFlag) {
    return (islandFlag & 1) != 0;
}

QString RctProtocol::eventTypeLabel(quint32 entryType) {
    const QString desc = faultDescriptions().value(static_cast<int>(entryType));
    return desc.isEmpty() ? QStringLiteral("#%1").arg(entryType)
                          : QStringLiteral("#%1 %2").arg(QString::number(entryType), desc);
}

QString RctProtocol::eventElement2Label(const EventLogEntry& e) {
    const QString raw = QStringLiteral("0x%1").arg(e.elem2, 8, 16, QLatin1Char('0'));
    if (e.entryType == EventLogEntry::kParameterChanged) {
        const RctOidInfo* info = findOidById(e.elem2);
        return info ? QStringLiteral("%1 (%2)").arg(info->name, raw) : QStringLiteral("%1 (%2)").arg(raw).arg(e.elem2);
    }
    if (e.elem2 == 0) return QStringLiteral("Beginn");
    if (static_cast<qint64>(e.elem2) >= e.timestampSec) {
        // Local time stored as if it were UTC, like the timestamp of the entry
        return QStringLiteral("Ende: %1").arg(
            QDateTime::fromSecsSinceEpoch(e.elem2, QTimeZone(0)).toString(QStringLiteral("dd.MM.yyyy HH:mm:ss")));
    }
    return QStringLiteral("%1 (%2)").arg(raw).arg(e.elem2);
}

QString RctProtocol::inverterStateLabel(int code) {
    switch (code) {
    case 0:
    case 2: return QStringLiteral("Standby");
    case 1: return QStringLiteral("Initialisierung");
    case 3: return QStringLiteral("Effizienz-Test");
    case 4: return QStringLiteral("Isolationsprüfung");
    case 5: return QStringLiteral("Insel-Check");
    case 6: return QStringLiteral("Leistungsprüfung");
    case 7: return QStringLiteral("Symmetrierung");
    case 8: return QStringLiteral("Relais-Test");
    case 9: return QStringLiteral("Netz passiv");
    case 10: return QStringLiteral("Batterie Vorbereitung");
    case 11: return QStringLiteral("Batterie passiv");
    case 12: return QStringLiteral("Hardware-Check");
    case 13: return QStringLiteral("Netzbetrieb (Feed in)");
    default: return QStringLiteral("Status #%1").arg(code);
    }
}

QString RctProtocol::batteryStatusLabel(int bitfield) {
    if (bitfield == 0) return QStringLiteral("Normal");
    const bool chg = (bitfield & (1 << 3)) != 0;
    const bool dis = (bitfield & (1 << 10)) != 0;
    if (chg && dis) return QStringLiteral("Kalibrierung");
    if (chg) return QStringLiteral("Kalibrier-Ladung");
    if (dis) return QStringLiteral("Kalibrier-Entladung");
    if ((bitfield & (1 << 11)) != 0) return QStringLiteral("Balancing angefordert");
    if ((bitfield & (1 << 8)) != 0) return QStringLiteral("Balancing aktiv");
    if ((bitfield & 1) != 0) return QStringLiteral("Getrennt");
    return QStringLiteral("Status 0x%1").arg(bitfield, 0, 16).toUpper();
}

QString RctProtocol::socStrategyLabel(int code) {
    switch (code) {
    case 0: return QStringLiteral("SOC = Ziel");
    case 1: return QStringLiteral("Konstant");
    case 2: return QStringLiteral("Extern");
    case 3: return QStringLiteral("Mittl. Batteriespannung");
    case 4: return QStringLiteral("Intern (Prognose)");
    case 5: return QStringLiteral("Zeitplan");
    default: return QStringLiteral("Modus #%1").arg(code);
    }
}

QVector<FaultItem> RctProtocol::decodeFaults(quint32 f0, quint32 f1, quint32 f2, quint32 f3) {
    const quint32 regs[4] = {f0, f1, f2, f3};
    const auto& descs = faultDescriptions();
    QVector<FaultItem> active;
    for (int r = 0; r < 4; ++r) {
        if (regs[r] == 0) continue;
        for (int b = 0; b < 32; ++b) {
            if ((regs[r] & (1u << b)) != 0) {
                const int bit = r * 32 + b;
                active.append(FaultItem{bit, descs.value(bit, QStringLiteral("Störung Bit #%1").arg(bit))});
            }
        }
    }
    return active;
}

} // namespace rct
