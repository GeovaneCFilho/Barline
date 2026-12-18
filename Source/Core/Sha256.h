#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

namespace barline
{

/// SHA-256 incremental. Usado para detectar stems duplicados (mesmos bytes de áudio).
class Sha256
{
public:
    Sha256() { reset(); }

    void reset();
    void update (const void* data, std::size_t size);
    /// Finaliza e devolve o hash em hexadecimal minúsculo. Depois disso, chame reset() para reutilizar.
    std::string finishHex();

private:
    void processBlock (const std::uint8_t* p);

    std::array<std::uint32_t, 8> state_ {};
    std::array<std::uint8_t, 64> buffer_ {};
    std::size_t bufferLen_ = 0;
    std::uint64_t totalBytes_ = 0;
};

} // namespace barline
