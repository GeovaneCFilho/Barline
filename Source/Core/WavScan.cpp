#include "Core/WavScan.h"

#include "Core/Sha256.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>

namespace barline
{
namespace
{
std::uint32_t le32 (const unsigned char* p) { return p[0] | (p[1] << 8) | (p[2] << 16) | (std::uint32_t (p[3]) << 24); }
std::uint16_t le16 (const unsigned char* p) { return std::uint16_t (p[0] | (p[1] << 8)); }

struct Format
{
    int tag = 0;
    int channels = 0;
    int sampleRate = 0;
    int bits = 0;
    int blockAlign = 0;
};

// Decodifica uma amostra inteira little-endian de 16, 24 ou 32 bits (com sinal).
inline std::int32_t readInt (const unsigned char* p, int bytes)
{
    switch (bytes)
    {
        case 2: return std::int16_t (p[0] | (p[1] << 8));
        case 3: { std::int32_t v = p[0] | (p[1] << 8) | (p[2] << 16); return (v & 0x800000) ? v - 0x1000000 : v; }
        default: return std::int32_t (le32 (p));
    }
}

FileStats fail (FileStats s, std::string msg)
{
    s.readable = false;
    s.error = std::move (msg);
    return s;
}
} // namespace

FileStats scanWavFile (const std::filesystem::path& path)
{
    FileStats s;
    s.file = path.filename().string();

    std::error_code ec;
    const auto fileSize = std::filesystem::file_size (path, ec);
    if (ec)
        return fail (s, "não foi possível abrir o arquivo");

    std::ifstream in (path, std::ios::binary);
    if (! in)
        return fail (s, "não foi possível abrir o arquivo");

    unsigned char head[12];
    in.read (reinterpret_cast<char*> (head), 12);
    if (in.gcount() < 12 || std::memcmp (head, "RIFF", 4) != 0 || std::memcmp (head + 8, "WAVE", 4) != 0)
        return fail (s, "não é um arquivo WAV (RIFF/WAVE)");

    // Percorre os chunks (JUNK, LIST etc. são pulados) até achar 'data'.
    Format fmt;
    bool haveFmt = false;
    std::uint64_t dataOffset = 0, dataSize = 0;
    bool haveData = false;
    std::uint64_t pos = 12;
    while (pos + 8 <= fileSize)
    {
        unsigned char ch[8];
        in.clear();
        in.seekg (std::streamoff (pos));
        in.read (reinterpret_cast<char*> (ch), 8);
        if (in.gcount() < 8)
            break;
        const std::uint64_t size = le32 (ch + 4);
        const std::uint64_t body = pos + 8;

        if (std::memcmp (ch, "fmt ", 4) == 0)
        {
            if (size < 16)
                return fail (s, "chunk 'fmt ' inválido");
            unsigned char f[40] = {};
            in.read (reinterpret_cast<char*> (f), std::streamsize (std::min<std::uint64_t> (size, 40)));
            fmt.tag = le16 (f);
            fmt.channels = le16 (f + 2);
            fmt.sampleRate = int (le32 (f + 4));
            fmt.blockAlign = le16 (f + 12);
            fmt.bits = le16 (f + 14);
            if (fmt.tag == 0xFFFE && size >= 26)
                fmt.tag = le16 (f + 24); // primeiros 2 bytes do GUID do subformato
            haveFmt = true;
        }
        else if (std::memcmp (ch, "data", 4) == 0)
        {
            dataOffset = body;
            dataSize = std::min<std::uint64_t> (size, fileSize > body ? fileSize - body : 0);
            haveData = true;
            break;
        }
        pos = body + size + (size & 1);
    }

    if (! haveFmt)
        return fail (s, "chunk 'fmt ' não encontrado");

    const bool isFloat = fmt.tag == 3;
    if (fmt.tag != 1 && fmt.tag != 3)
        return fail (s, "formato não suportado (tag " + std::to_string (fmt.tag) + ")");
    if (fmt.channels < 1 || fmt.sampleRate < 1)
        return fail (s, "cabeçalho inválido");
    const bool okBits = isFloat ? (fmt.bits == 32 || fmt.bits == 64)
                                : (fmt.bits == 16 || fmt.bits == 24 || fmt.bits == 32);
    if (! okBits)
        return fail (s, "bit depth não suportado: " + std::to_string (fmt.bits));

    s.sampleRate = fmt.sampleRate;
    s.bitDepth = fmt.bits;
    s.channels = fmt.channels;
    s.isFloat = isFloat;

    const int bytesPerSample = fmt.bits / 8;
    const std::uint64_t frameBytes = std::uint64_t (bytesPerSample) * std::uint64_t (fmt.channels);
    s.frames = haveData ? dataSize / frameBytes : 0;
    s.durationS = double (s.frames) / double (s.sampleRate);
    s.readable = true;

    if (s.frames == 0)
        return s; // arquivo sem amostras (empty_file)

    // --- leitura em blocos ---------------------------------------------------------------
    constexpr std::uint64_t kBlockFrames = 1 << 16;
    std::vector<unsigned char> buffer (kBlockFrames * frameBytes);
    s.decimated.reserve (std::size_t (s.frames / kDecimation + 1));

    Sha256 hash;
    in.clear();
    in.seekg (std::streamoff (dataOffset));

    const double scale = isFloat ? 1.0 : 1.0 / double (std::uint64_t (1) << (fmt.bits - 1));
    const std::int64_t fullScaleInt = isFloat ? 0 : (std::int64_t (1) << (fmt.bits - 1)) - 1;
    bool dualMono = fmt.channels == 2;
    bool anyNonZero = false;
    std::uint64_t firstNonZero = 0;
    double peak = 0.0;
    std::uint64_t fullScale = 0;

    for (std::uint64_t done = 0; done < s.frames;)
    {
        const std::uint64_t n = std::min (kBlockFrames, s.frames - done);
        in.read (reinterpret_cast<char*> (buffer.data()), std::streamsize (n * frameBytes));
        if (std::uint64_t (in.gcount()) < n * frameBytes)
            return fail (s, "arquivo truncado durante a leitura");
        hash.update (buffer.data(), std::size_t (n * frameBytes));

        const unsigned char* p = buffer.data();
        for (std::uint64_t i = 0; i < n; ++i)
        {
            double sum = 0.0;
            bool frameNonZero = false;
            double first = 0.0;
            for (int c = 0; c < fmt.channels; ++c, p += bytesPerSample)
            {
                double v;
                bool isZero;
                bool atFullScale;
                if (isFloat)
                {
                    if (bytesPerSample == 4) { float f; std::memcpy (&f, p, 4); v = f; }
                    else { std::memcpy (&v, p, 8); }
                    isZero = v == 0.0;
                    atFullScale = std::fabs (v) >= 1.0;
                }
                else
                {
                    const auto raw = readInt (p, bytesPerSample);
                    v = double (raw) * scale;
                    isZero = raw == 0;
                    const std::int64_t mag = raw < 0 ? -std::int64_t (raw) : std::int64_t (raw);
                    atFullScale = mag >= fullScaleInt;
                }
                if (c == 0) first = v;
                if (c == 1 && v != first) dualMono = false;
                if (! isZero) frameNonZero = true;
                if (atFullScale) ++fullScale;
                peak = std::max (peak, std::fabs (v));
                sum += v;
            }
            if (frameNonZero && ! anyNonZero)
            {
                anyNonZero = true;
                firstNonZero = done + i;
            }
            if (((done + i) % kDecimation) == 0)
                s.decimated.push_back (float (sum / double (fmt.channels)));
        }
        done += n;
    }

    s.audioHash = hash.finishHex();
    s.peak = peak;
    s.fullScaleSamples = fullScale;
    s.silent = ! anyNonZero;
    s.dualMono = dualMono && anyNonZero;
    s.firstAudioS = anyNonZero ? double (firstNonZero) / double (s.sampleRate) : -1.0;
    return s;
}

} // namespace barline
