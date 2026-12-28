// SPDX-License-Identifier: GPL-3.0-or-later
#include "LhaArchive.h"

#include <algorithm>
#include <array>
#include <functional>
#include <queue>
#include <vector>

namespace {

// Kenngrößen von -lh5-
constexpr int WindowSize = 8192;
constexpr int MaxMatch = 256;
constexpr int Threshold = 3;
constexpr int NC = 256 + MaxMatch - Threshold + 1;  // Zeichen und Längen: 510
constexpr int NP = 14;                               // Distanzklassen
constexpr int NT = 19;                               // Codelängen
constexpr int TBits = 5, PBits = 4, CBits = 9;
constexpr int MaxCodeLength = 16;
constexpr int BlockSymbols = 16384;
constexpr int MaxChain = 256;

class BitWriter
{
public:
    void put(int count, quint32 value)
    {
        for (int i = count - 1; i >= 0; --i) {
            m_current = uchar((m_current << 1) | ((value >> i) & 1));
            if (++m_filled == 8) {
                m_out.append(char(m_current));
                m_filled = 0;
                m_current = 0;
            }
        }
    }
    QByteArray finish()
    {
        if (m_filled)
            put(8 - m_filled, 0);
        return m_out;
    }

private:
    QByteArray m_out;
    uchar m_current = 0;
    int m_filled = 0;
};

class BitReader
{
public:
    explicit BitReader(const QByteArray &data) : m_data(data) {}
    int bit()
    {
        const qsizetype byte = m_position >> 3;
        if (byte >= m_data.size()) {
            m_overrun = true;
            return 0;
        }
        const int b = (uchar(m_data.at(byte)) >> (7 - (m_position & 7))) & 1;
        ++m_position;
        return b;
    }
    int bits(int count)
    {
        int v = 0;
        while (count-- > 0)
            v = (v << 1) | bit();
        return v;
    }
    bool overrun() const { return m_overrun; }

private:
    const QByteArray &m_data;
    qint64 m_position = 0;
    bool m_overrun = false;
};

// Kanonischer Huffman-Code. Bei höchstens einem benutzten Symbol ist single
// gesetzt; das Format speichert dann nur dieses Symbol und keine Codes.
struct Code
{
    std::vector<int> length;
    std::vector<quint32> bits;
    int single = -1;
};

void assignBits(Code &code)
{
    code.bits.assign(code.length.size(), 0);
    quint32 next = 0;
    for (int len = 1; len <= MaxCodeLength; ++len) {
        for (size_t s = 0; s < code.length.size(); ++s) {
            if (code.length[s] == len)
                code.bits[s] = next++;
        }
        next <<= 1;
    }
}

Code makeCode(std::vector<quint32> freq)
{
    Code code;
    const int n = int(freq.size());
    code.length.assign(freq.size(), 0);
    int used = 0, last = 0;
    for (int i = 0; i < n; ++i) {
        if (freq[size_t(i)]) {
            ++used;
            last = i;
        }
    }
    if (used <= 1) {
        code.single = last;
        code.bits.assign(freq.size(), 0);
        return code;
    }
    for (;;) {
        using Node = std::pair<quint64, int>;
        std::priority_queue<Node, std::vector<Node>, std::greater<Node>> heap;
        std::vector<int> parent(size_t(2 * n), -1);
        for (int i = 0; i < n; ++i) {
            if (freq[size_t(i)])
                heap.push({freq[size_t(i)], i});
        }
        int next = n;
        while (heap.size() > 1) {
            const Node a = heap.top(); heap.pop();
            const Node b = heap.top(); heap.pop();
            parent[size_t(a.second)] = parent[size_t(b.second)] = next;
            heap.push({a.first + b.first, next++});
        }
        int longest = 0;
        for (int i = 0; i < n; ++i) {
            if (!freq[size_t(i)])
                continue;
            int depth = 0;
            for (int p = parent[size_t(i)]; p >= 0; p = parent[size_t(p)])
                ++depth;
            code.length[size_t(i)] = depth;
            longest = std::max(longest, depth);
        }
        if (longest <= MaxCodeLength)
            break;
        // Zu tiefer Baum: Häufigkeiten angleichen und erneut versuchen.
        for (quint32 &f : freq) {
            if (f)
                f = f / 2 + 1;
        }
    }
    assignBits(code);
    return code;
}

int distanceClass(int distanceMinusOne)
{
    int c = 0;
    while (distanceMinusOne) {
        ++c;
        distanceMinusOne >>= 1;
    }
    return c;
}

struct Token
{
    quint16 symbol;     // Zeichen oder 256 + Länge - Threshold
    quint16 distance;   // Abstand - 1, nur bei Wiederholungen
};

// Codelängen der Distanz- und Längentabelle schreiben.
void writeSmallTable(BitWriter &out, const Code &code, int countBits, int special)
{
    if (code.single >= 0) {
        out.put(countBits, 0);
        out.put(countBits, quint32(code.single));
        return;
    }
    int n = int(code.length.size());
    while (n > 0 && code.length[size_t(n - 1)] == 0)
        --n;
    out.put(countBits, quint32(n));
    int i = 0;
    while (i < n) {
        const int k = code.length[size_t(i++)];
        if (k <= 6)
            out.put(3, quint32(k));
        else
            out.put(k - 3, (1u << (k - 3)) - 2);   // k-4 Einsen, dann eine Null
        if (i == special) {
            while (i < 6 && i < n && code.length[size_t(i)] == 0)
                ++i;
            out.put(2, quint32(i - 3));
        }
    }
}

// Lauflängen der Nullen in der Zeichentabelle zusammenfassen und je Eintrag
// (Symbol, Zahl der Zusatzbits, Zusatzbits) melden.
template<typename Output>
void walkCharLengths(const Code &code, int n, Output output)
{
    int i = 0;
    while (i < n) {
        const int k = code.length[size_t(i++)];
        if (k) {
            output(k + 2, 0, 0);
            continue;
        }
        int run = 1;
        while (i < n && code.length[size_t(i)] == 0) {
            ++i;
            ++run;
        }
        if (run <= 2) {
            while (run--)
                output(0, 0, 0);
        } else if (run <= 18) {
            output(1, 4, run - 3);
        } else if (run == 19) {
            output(0, 0, 0);
            output(1, 4, 15);
        } else {
            output(2, CBits, run - 20);
        }
    }
}

void writeBlock(BitWriter &out, const std::vector<Token> &tokens)
{
    std::vector<quint32> charFreq(NC, 0), distFreq(NP, 0), lengthFreq(NT, 0);
    for (const Token &t : tokens) {
        ++charFreq[t.symbol];
        if (t.symbol >= 256)
            ++distFreq[size_t(distanceClass(t.distance))];
    }
    const Code chars = makeCode(charFreq);
    const Code dists = makeCode(distFreq);

    out.put(16, quint32(tokens.size()));
    if (chars.single >= 0) {
        out.put(TBits, 0);
        out.put(TBits, 0);
        out.put(CBits, 0);
        out.put(CBits, quint32(chars.single));
    } else {
        int n = NC;
        while (n > 0 && chars.length[size_t(n - 1)] == 0)
            --n;
        walkCharLengths(chars, n, [&](int s, int, int) { ++lengthFreq[size_t(s)]; });
        const Code lengths = makeCode(lengthFreq);
        writeSmallTable(out, lengths, TBits, 3);
        out.put(CBits, quint32(n));
        walkCharLengths(chars, n, [&](int s, int extraBits, int extra) {
            out.put(lengths.length[size_t(s)], lengths.bits[size_t(s)]);
            out.put(extraBits, quint32(extra));
        });
    }
    writeSmallTable(out, dists, PBits, -1);

    for (const Token &t : tokens) {
        out.put(chars.length[t.symbol], chars.bits[t.symbol]);
        if (t.symbol >= 256) {
            const int c = distanceClass(t.distance);
            out.put(dists.length[size_t(c)], dists.bits[size_t(c)]);
            if (c > 1)
                out.put(c - 1, t.distance & ((1u << (c - 1)) - 1));
        }
    }
}

// Decoder für einen kanonischen Code, Bit für Bit.
class SymbolReader
{
public:
    bool init(const Code &code)
    {
        m_single = code.single;
        m_count.fill(0);
        m_symbols.clear();
        if (m_single >= 0)
            return true;
        for (int len = 1; len <= MaxCodeLength; ++len) {
            for (size_t s = 0; s < code.length.size(); ++s) {
                if (code.length[s] == len) {
                    ++m_count[size_t(len)];
                    m_symbols.push_back(int(s));
                }
            }
        }
        // Der Code muss vollständig sein (Kraft-Summe genau 1).
        quint32 sum = 0;
        for (int len = 1; len <= MaxCodeLength; ++len)
            sum += quint32(m_count[size_t(len)]) << (MaxCodeLength - len);
        return sum == (1u << MaxCodeLength);
    }
    int read(BitReader &in) const
    {
        if (m_single >= 0)
            return m_single;
        int code = 0, first = 0, index = 0;
        for (int len = 1; len <= MaxCodeLength; ++len) {
            code |= in.bit();
            const int count = m_count[size_t(len)];
            if (code - first < count)
                return m_symbols[size_t(index + code - first)];
            index += count;
            first = (first + count) << 1;
            code <<= 1;
        }
        return -1;
    }

private:
    int m_single = -1;
    std::array<int, MaxCodeLength + 1> m_count{};
    std::vector<int> m_symbols;
};

bool readSmallTable(BitReader &in, int size, int countBits, int special, SymbolReader &reader)
{
    Code code;
    code.length.assign(size_t(size), 0);
    const int n = in.bits(countBits);
    if (n == 0) {
        code.single = in.bits(countBits);
        return code.single < size && reader.init(code);
    }
    if (n > size)
        return false;
    int i = 0;
    while (i < n) {
        int k = in.bits(3);
        if (k == 7) {
            while (in.bit()) {
                if (++k > MaxCodeLength)
                    return false;
            }
        }
        code.length[size_t(i++)] = k;
        if (i == special)
            i += in.bits(2);
    }
    return i <= size && reader.init(code);
}

bool readCharTable(BitReader &in, const SymbolReader &lengths, SymbolReader &reader)
{
    Code code;
    code.length.assign(NC, 0);
    const int n = in.bits(CBits);
    if (n == 0) {
        code.single = in.bits(CBits);
        return code.single < NC && reader.init(code);
    }
    if (n > NC)
        return false;
    int i = 0;
    while (i < n) {
        const int s = lengths.read(in);
        if (s < 0 || in.overrun())
            return false;
        if (s == 0)
            ++i;
        else if (s == 1)
            i += in.bits(4) + 3;
        else if (s == 2)
            i += in.bits(CBits) + 20;
        else
            code.length[size_t(i++)] = s - 2;
    }
    return i <= NC && reader.init(code);
}

void put16(QByteArray &b, quint32 v)
{
    b.append(char(v & 0xFF));
    b.append(char((v >> 8) & 0xFF));
}

void put32(QByteArray &b, quint32 v)
{
    put16(b, v & 0xFFFF);
    put16(b, v >> 16);
}

quint32 get16(const QByteArray &b, int at)
{
    return quint32(uchar(b.at(at))) | (quint32(uchar(b.at(at + 1))) << 8);
}

quint32 get32(const QByteArray &b, int at)
{
    return get16(b, at) | (get16(b, at + 2) << 16);
}

quint32 dosDateTime(const QDateTime &when)
{
    QDateTime t = when.toLocalTime();
    if (!t.isValid() || t.date().year() < 1980)
        t = QDateTime(QDate(1980, 1, 1), QTime(0, 0));
    else if (t.date().year() > 2107)
        t = QDateTime(QDate(2107, 12, 31), QTime(23, 59, 58));
    const QDate d = t.date();
    const QTime c = t.time();
    return (quint32(d.year() - 1980) << 25) | (quint32(d.month()) << 21) | (quint32(d.day()) << 16)
         | (quint32(c.hour()) << 11) | (quint32(c.minute()) << 5) | quint32(c.second() / 2);
}

}

quint16 Lha::crc16(const QByteArray &data)
{
    static const auto table = [] {
        std::array<quint16, 256> t{};
        for (int i = 0; i < 256; ++i) {
            int r = i;
            for (int j = 0; j < 8; ++j)
                r = (r & 1) ? (r >> 1) ^ 0xA001 : r >> 1;
            t[size_t(i)] = quint16(r);
        }
        return t;
    }();
    quint16 crc = 0;
    for (const char c : data)
        crc = quint16(table[(crc ^ uchar(c)) & 0xFF] ^ (crc >> 8));
    return crc;
}

QByteArray Lha::compress(const QByteArray &data, const Progress &progress)
{
    BitWriter out;
    const uchar *p = reinterpret_cast<const uchar *>(data.constData());
    const qint64 size = data.size();

    constexpr int HashSize = 1 << 15;
    std::vector<qint64> head(HashSize, -1);
    std::vector<qint64> previous(WindowSize, -1);
    const auto insert = [&](qint64 at) {
        if (at + Threshold > size)
            return;
        const int h = ((p[at] << 10) ^ (p[at + 1] << 5) ^ p[at + 2]) & (HashSize - 1);
        previous[size_t(at & (WindowSize - 1))] = head[size_t(h)];
        head[size_t(h)] = at;
    };
    const auto findMatch = [&](qint64 at, qint64 &distance) {
        distance = 0;
        const int limit = int(std::min<qint64>(MaxMatch, size - at));
        if (limit < Threshold)
            return 0;
        const int h = ((p[at] << 10) ^ (p[at + 1] << 5) ^ p[at + 2]) & (HashSize - 1);
        int best = Threshold - 1;
        int chain = MaxChain;
        for (qint64 c = head[size_t(h)]; c >= 0 && at - c < WindowSize && chain-- > 0;
             c = previous[size_t(c & (WindowSize - 1))]) {
            if (p[c + best] != p[at + best])
                continue;
            int len = 0;
            while (len < limit && p[c + len] == p[at + len])
                ++len;
            if (len > best) {
                best = len;
                distance = at - c;
                if (len == limit)
                    break;
            }
        }
        return distance ? best : 0;
    };

    std::vector<Token> tokens;
    tokens.reserve(BlockSymbols);
    qint64 at = 0;
    qint64 distance = 0;
    int length = findMatch(0, distance);
    while (at < size) {
        // Verzögerte Auswahl: beginnt am nächsten Byte eine längere
        // Wiederholung, wird hier nur ein einzelnes Zeichen geschrieben.
        insert(at);
        qint64 nextDistance = 0;
        int nextLength = 0;
        if (length < MaxMatch)
            nextLength = findMatch(at + 1, nextDistance);
        if (length >= Threshold && nextLength <= length) {
            tokens.push_back({quint16(256 + length - Threshold), quint16(distance - 1)});
            for (qint64 i = at + 1; i < at + length; ++i)
                insert(i);
            at += length;
            length = findMatch(at, distance);
        } else {
            tokens.push_back({quint16(p[at]), 0});
            ++at;
            length = nextLength;
            distance = nextDistance;
        }
        if (tokens.size() == BlockSymbols) {
            writeBlock(out, tokens);
            tokens.clear();
            if (progress && !progress(at))
                return {};
        }
    }
    if (!tokens.empty())
        writeBlock(out, tokens);
    if (progress && !progress(size))
        return {};
    return out.finish();
}

QByteArray Lha::decompress(const QByteArray &packed, qsizetype originalSize, bool *ok,
                           const Progress &progress)
{
    *ok = false;
    QByteArray out;
    // Der Größe im Header nicht blind vertrauen: 1 Bit ergibt höchstens 256 Bytes.
    if (originalSize < 0 || originalSize / 2048 > packed.size() + 1)
        return out;
    out.reserve(originalSize);
    BitReader in(packed);
    while (out.size() < originalSize) {
        int count = in.bits(16);
        SymbolReader lengths, chars, dists;
        if (count == 0 || !readSmallTable(in, NT, TBits, 3, lengths)
            || !readCharTable(in, lengths, chars)
            || !readSmallTable(in, NP, PBits, -1, dists))
            return out;
        while (count-- > 0 && out.size() < originalSize) {
            const int s = chars.read(in);
            if (s < 0 || in.overrun())
                return out;
            if (s < 256) {
                out.append(char(s));
                continue;
            }
            const int length = s - 256 + Threshold;
            const int c = dists.read(in);
            if (c < 0)
                return out;
            const int d = c <= 1 ? c : (1 << (c - 1)) + in.bits(c - 1);
            const qsizetype from = out.size() - d - 1;
            if (from < 0 || in.overrun() || out.size() + length > originalSize)
                return out;
            for (int i = 0; i < length; ++i)
                out.append(out.at(from + i));
        }
        if (progress && !progress(out.size()))
            return out;
    }
    *ok = !in.overrun();
    return out;
}

bool Lha::Writer::writeEntry(const char *method, const QString &path, const QByteArray &packed,
                             qint64 originalSize, quint16 crc, const QDateTime &modified)
{
    QString name = path.normalized(QString::NormalizationForm_C);
    for (const QChar c : name) {
        if (c.unicode() > 0xFF || c.unicode() < 0x20 || c == QLatin1Char('\\')) {
            m_error = tr("The file name \"%1\" contains characters that cannot be used on the Amiga.").arg(path);
            return false;
        }
    }
    name.replace(QLatin1Char('/'), QLatin1Char('\\'));
    const QByteArray nameBytes = name.toLatin1();
    if (nameBytes.size() > MaxPathBytes) {
        m_error = tr("The path \"%1\" is too long for an LhA archive.").arg(path);
        return false;
    }
    if (packed.size() > 0x7FFFFFFF || originalSize > 0x7FFFFFFF) {
        m_error = tr("The file \"%1\" is too large for an LhA archive.").arg(path);
        return false;
    }

    QByteArray body(method);
    put32(body, quint32(packed.size()));
    put32(body, quint32(originalSize));
    put32(body, dosDateTime(modified));
    // Attribut 0: Der Amiga liest dieses Byte als Schutzbits, 0 heißt "rwed".
    body.append('\0');
    body.append('\0');                           // Headerstufe 0
    body.append(char(nameBytes.size()));
    body.append(nameBytes);
    put16(body, crc);

    uchar checksum = 0;
    for (const char c : std::as_const(body))
        checksum = uchar(checksum + uchar(c));
    QByteArray header;
    header.append(char(body.size()));
    header.append(char(checksum));
    header.append(body);
    if (m_device->write(header) != header.size() || m_device->write(packed) != packed.size()) {
        m_error = m_device->errorString();
        return false;
    }
    return true;
}

bool Lha::Writer::addFile(const QString &path, const QByteArray &data, const QDateTime &modified,
                          const Progress &progress)
{
    QByteArray packed;
    if (!data.isEmpty()) {
        packed = compress(data, progress);
        if (packed.isEmpty()) {
            m_canceled = true;
            return false;
        }
    }
    const quint16 crc = crc16(data);
    if (data.isEmpty() || packed.size() >= data.size())
        return writeEntry("-lh0-", path, data, data.size(), crc, modified);
    return writeEntry("-lh5-", path, packed, data.size(), crc, modified);
}

bool Lha::Writer::addDirectory(const QString &path, const QDateTime &modified)
{
    return writeEntry("-lhd-", path + QLatin1Char('/'), {}, 0, 0, modified);
}

bool Lha::Writer::finish()
{
    if (m_device->write("\0", 1) == 1)
        return true;
    m_error = m_device->errorString();
    return false;
}

bool Lha::verify(QIODevice *device, const std::function<bool(const Entry &)> &visitor, QString *error)
{
    const auto fail = [error](const QString &text) {
        if (error)
            *error = text;
        return false;
    };
    const QString corrupt = QCoreApplication::translate("LhaWriter", "The archive is damaged.");
    for (;;) {
        const QByteArray sizeByte = device->read(1);
        if (sizeByte.size() != 1)
            return fail(corrupt);
        const int size = uchar(sizeByte.at(0));
        if (size == 0)
            return true;
        const QByteArray header = device->read(size + 1);
        if (header.size() != size + 1 || size < 22)
            return fail(corrupt);
        uchar checksum = 0;
        for (int i = 1; i < header.size(); ++i)
            checksum = uchar(checksum + uchar(header.at(i)));
        const int nameLength = uchar(header.at(20));
        if (checksum != uchar(header.at(0)) || header.at(19) != 0 || size != 22 + nameLength)
            return fail(corrupt);
        Entry e;
        e.method = header.mid(1, 5);
        e.originalSize = get32(header, 10);
        e.path = QString::fromLatin1(header.mid(21, nameLength)).replace(QLatin1Char('\\'), QLatin1Char('/'));
        const qint64 packedSize = get32(header, 6);
        const QByteArray packed = device->read(packedSize);
        if (packed.size() != packedSize)
            return fail(corrupt);
        bool ok = true;
        if (e.method == "-lh5-")
            e.data = decompress(packed, qsizetype(e.originalSize), &ok);
        else
            e.data = packed;
        if (!ok || e.data.size() != e.originalSize || crc16(e.data) != get16(header, 21 + nameLength))
            return fail(corrupt);
        if (visitor && !visitor(e))
            return false;
    }
}
