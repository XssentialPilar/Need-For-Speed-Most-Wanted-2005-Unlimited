#pragma once

#include <windows.h>

// PC 1.3 uses absolute addresses as well as RVAs. Resources, timestamps and
// trailing file data can vary without moving the code or its data tables.
enum { MwGameCodeBytes = 0x48e2a5, MwGameTableRva = 0x490000 };

static inline BOOL MwGameNtOffset(LONG offset) {
    return offset >= (LONG)sizeof(IMAGE_DOS_HEADER) &&
           (DWORD)offset <= 0x1000 - sizeof(IMAGE_NT_HEADERS32) - 3 * sizeof(IMAGE_SECTION_HEADER);
}

static inline BOOL MwGameHeader(const IMAGE_NT_HEADERS32 *nt) {
    const DWORD alignment = nt->OptionalHeader.FileAlignment;
    return nt->Signature == IMAGE_NT_SIGNATURE &&
           nt->FileHeader.Machine == IMAGE_FILE_MACHINE_I386 &&
           (nt->FileHeader.Characteristics & (IMAGE_FILE_EXECUTABLE_IMAGE | IMAGE_FILE_DLL)) ==
               IMAGE_FILE_EXECUTABLE_IMAGE &&
           nt->FileHeader.SizeOfOptionalHeader == sizeof(IMAGE_OPTIONAL_HEADER32) &&
           nt->FileHeader.NumberOfSections >= 3 && nt->FileHeader.NumberOfSections <= 96 &&
           nt->OptionalHeader.Magic == IMAGE_NT_OPTIONAL_HDR32_MAGIC &&
           nt->OptionalHeader.ImageBase == 0x400000 &&
           nt->OptionalHeader.AddressOfEntryPoint == 0x3c4040 &&
           nt->OptionalHeader.SectionAlignment == 0x1000 &&
           alignment >= 0x200 && alignment <= 0x1000 && !(alignment & (alignment - 1)) &&
           nt->OptionalHeader.SizeOfHeaders <= 0x1000 &&
           nt->OptionalHeader.SizeOfImage >= 0x5c7000;
}

// File alignment may change after a localized resource edit. Only the mapped
// addresses, required contents and access permissions must remain the same.
static inline BOOL MwGameSection(const IMAGE_SECTION_HEADER *s, DWORD rva, DWORD initialized,
                                 DWORD mapped, DWORD capacity, DWORD permissions) {
    return s->VirtualAddress == rva &&
           s->SizeOfRawData >= initialized && s->SizeOfRawData <= capacity &&
           s->Misc.VirtualSize >= mapped && s->Misc.VirtualSize <= capacity &&
           (s->Characteristics & (permissions | IMAGE_SCN_MEM_DISCARDABLE)) == permissions;
}

static inline BOOL MwGameSections(const IMAGE_SECTION_HEADER *s) {
    return MwGameSection(&s[0], 0x1000, MwGameCodeBytes, MwGameCodeBytes, 0x48f000,
                         IMAGE_SCN_MEM_EXECUTE | IMAGE_SCN_MEM_READ) &&
           MwGameSection(&s[1], MwGameTableRva, 0x5971d, 0x5971d, 0x5a000, IMAGE_SCN_MEM_READ) &&
           MwGameSection(&s[2], 0x4ea000, 0x23514, 0xdce10, 0xdd000, IMAGE_SCN_MEM_READ | IMAGE_SCN_MEM_WRITE);
}

// PC 1.3 speed, race RPM and Drag RPM update entries. A correct .text with
// shifted .rdata would otherwise reach the wrong virtual methods.
static const struct { DWORD offset, method; } mwGameInstruments[] = {
    {0x121d8, 0x57a540}, {0x12264, 0x57a6e0}, {0x12620, 0x57d130}
};

static inline BOOL MwGameTables(const BYTE *tables) {
    for (unsigned i = 0; i < sizeof(mwGameInstruments) / sizeof(mwGameInstruments[0]); ++i) {
        const DWORD target = *(const DWORD *)(tables + mwGameInstruments[i].offset);
        if (target == mwGameInstruments[i].method) continue;
        // A loaded mod may already own the dispatch slot. Permit executable
        // code outside the game image, but never another offset inside it.
        MEMORY_BASIC_INFORMATION info;
        if (!VirtualQuery((const void *)(ULONG_PTR)target, &info, sizeof(info)) ||
            info.State != MEM_COMMIT || (ULONG_PTR)info.AllocationBase == 0x400000 ||
            (info.Protect & PAGE_GUARD) || !(info.Protect & (PAGE_EXECUTE | PAGE_EXECUTE_READ |
             PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY))) return FALSE;
    }
    return TRUE;
}
