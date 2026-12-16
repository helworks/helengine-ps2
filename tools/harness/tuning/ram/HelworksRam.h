// SPDX-License-Identifier: GPL-3.0+
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>

/// <summary>Linear EE data storage in the part of the first 256 MiB normally mapped to null handlers.</summary>
class HelworksRam
{
public:
    /// <summary>Native retail EE memory remains owned by PCSX2.</summary>
    static constexpr std::uint32_t Base = 32u << 20;
    /// <summary>Exclusive physical boundary immediately before EE hardware registers.</summary>
    static constexpr std::uint32_t Limit = 256u << 20;
    /// <summary>Only the extra 224 MiB are allocated and serialized by the extension.</summary>
    static constexpr std::uint32_t Bytes = Limit - Base;

    /// <summary>Validate the profile against the active PCSX2 base and clear RAM on reset.</summary>
    bool Open(const char* mode, std::uint32_t nativeBytes)
    {
        Close();
        if (!mode)
            return true;
        if (nativeBytes != Base)
            return false;
        if (std::strcmp(mode, "32") == 0)
            return true;
        if (std::strcmp(mode, "256") != 0)
            return false;
        Storage.reset(static_cast<unsigned char*>(std::calloc(Bytes, 1)));
        if (!Storage)
            return false;
        std::fprintf(stderr, "HELWORKS_PS2_RAM {\"event\":\"active\",\"native_mib\":32,"
                             "\"extra_mib\":224,\"total_mib\":256}\n");
        return true;
    }

    /// <summary>Release owned memory before the next reset or host memory teardown.</summary>
    void Close()
    {
        Storage.reset();
        ReadMask = WriteMask = 0;
    }

    /// <summary>Distinguish normal and extended state archive profiles.</summary>
    bool Active() const { return Storage != nullptr; }

    /// <summary>Return the exact expansion payload for the EE state archive.</summary>
    unsigned char* Data() const { return Storage.get(); }

    /// <summary>Read a complete EE scalar or quadword without alignment assumptions.</summary>
    template <class T>
    bool Read(std::uint32_t address, T& value)
    {
        if (!Valid(address, sizeof(T)))
            return false;
        std::memcpy(&value, Data() + (address - Base), sizeof(T));
        Record(ReadMask, "read", address);
        return true;
    }

    /// <summary>Write only if all bytes fall inside the unused retail physical range.</summary>
    template <class T>
    bool Write(std::uint32_t address, const T& value)
    {
        if (!Valid(address, sizeof(T)))
            return false;
        std::memcpy(Data() + (address - Base), &value, sizeof(T));
        Record(WriteMask, "write", address);
        return true;
    }

private:
    /// <summary>Backing bytes independent of the PCSX2 fastmem and DMA allocations.</summary>
    std::unique_ptr<unsigned char, decltype(&std::free)> Storage{nullptr, &std::free};
    /// <summary>One read coverage bit for each 32 MiB expansion slice.</summary>
    std::uint32_t ReadMask = 0;
    /// <summary>One write coverage bit for each 32 MiB expansion slice.</summary>
    std::uint32_t WriteMask = 0;

    /// <summary>Use subtraction at the upper bound to reject wrapping accesses.</summary>
    bool Valid(std::uint32_t address, std::size_t width) const
    {
        return Active() && address >= Base && width <= Limit - Base && address <= Limit - width;
    }

    /// <summary>Log each direction once after all seven extended slices have been touched.</summary>
    static void Record(std::uint32_t& mask, const char* direction, std::uint32_t address)
    {
        if (mask == 0xfe)
            return;
        mask |= 1u << (address >> 25);
        if (mask == 0xfe)
            std::fprintf(stderr, "HELWORKS_PS2_RAM {\"event\":\"%s\",\"slice_mask\":254}\n", direction);
    }
};

/// <summary>Share the single EE backing store between VTLB callbacks and state serialization.</summary>
inline HelworksRam HelworksEE;
