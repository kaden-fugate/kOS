#include "elf.h"

#include "drivers/serial.h"

#include "kutil/consts.h"
#include "kutil/string.h"

#define ELF64_HEADER_SIZE         64
#define ELF64_PROGRAM_HEADER_SIZE 56

// ELF identification
/* ----------------------------------------------------------------------- *\
|   MAGIC   |   CLASS   |   DATA    | VERSION |  OSABI  | ABIVERS |   PAD   |
+-----------+-----------+-----------+---------+---------+---------+---------+
|   0 - 3   |     4     |     5     |    6    |    7    |    8    |  9-15   |
\* ----------------------------------------------------------------------- */
#define EI_MAG00      0 
#define EI_MAG01      1
#define EI_MAG02      2
#define EI_MAG03      3
#define EI_CLASS      4
#define EI_DATA       5
#define EI_VERSION    6
#define EI_OSABI      7
#define EI_ABIVERSION 8
#define EI_PAD        9
#define EI_NIDENT     16

// ELF HEADER INFO
// files class/identity
#define ELFCLASS64 2

// files encoding
#define ELFDATA2LSB 1

// files version
#define EV_CURRENT 1

// identifies OS/ABI specific elf extensions used by this file
#define ELFOSABI_NONE 0

// object file type
#define ET_EXEC 2

// requested architecture for the file
#define EM_X86_64 62

// ELF PROGRAM HEADER INFO
// program header type
#define PT_NULL 0
#define PT_LOAD 1
#define XF_BIT  1
#define WF_BIT  2
#define RF_BIT  4

// error codes
// elf header validation header error codes
enum elf_error {
    // general parsing / caller errors.
    ELF_ERR_INVALID_ARG          = 100,
    ELF_ERR_IMAGE_TOO_SMALL      = 101,

    // ELF64 main-header errors. */
    ELF_ERR_EHDR_SIZE            = 110,
    ELF_ERR_IDENT_MAGIC          = 111,
    ELF_ERR_IDENT_CLASS          = 112,
    ELF_ERR_IDENT_DATA           = 113,
    ELF_ERR_IDENT_VERSION        = 114,
    ELF_ERR_IDENT_OSABI          = 115,
    ELF_ERR_IDENT_ABI_VERSION    = 116,
    ELF_ERR_IDENT_PADDING        = 117,
    ELF_ERR_EHDR_TYPE            = 118,
    ELF_ERR_EHDR_MACHINE         = 119,
    ELF_ERR_EHDR_VERSION         = 120,

    // program-header table errors.
    ELF_ERR_PHDR_ENTRY_SIZE      = 130,
    ELF_ERR_PHDR_TABLE_RANGE     = 131,

    // PT_LOAD segment errors.
    ELF_ERR_SEG_FILE_SIZE        = 140,
    ELF_ERR_SEG_FILE_RANGE       = 141,
    ELF_ERR_SEG_EMPTY            = 142,
    ELF_ERR_SEG_VADDR_LOW        = 143,
    ELF_ERR_SEG_VADDR_RANGE      = 144,
    ELF_ERR_SEG_PAGE_OFFSET      = 145,
    ELF_ERR_SEG_WX               = 146,
    ELF_ERR_SEG_OVERLAP          = 147,

    // program validation errors.
    ELF_ERR_NO_LOAD_SEGMENT      = 150,
    ELF_ERR_ENTRY_NOT_EXEC       = 151,
};

typedef struct {
    uint8_t  e_ident[16];
    uint16_t e_type;
    uint16_t e_machine;
    uint32_t e_version;
    uint64_t e_entry;
    uint64_t e_phoff;
    uint64_t e_shoff;
    uint32_t e_flags;
    uint16_t e_ehsize;
    uint16_t e_phentsize;
    uint16_t e_phnum;
    uint16_t e_shentsize;
    uint16_t e_shnum;
    uint16_t e_shstrndx;
} __attribute__((packed)) elf64_ehdr;

typedef struct {
    uint32_t p_type;
    uint32_t p_flags;
    uint64_t p_offset;
    uint64_t p_vaddr;
    uint64_t p_paddr;
    uint64_t p_filesz;
    uint64_t p_memsz;
    uint64_t p_align;
} __attribute__((packed)) elf64_phdr;

typedef struct {
    const elf64_ehdr *header;
    const elf64_phdr *program_headers;
    uint16_t          program_count;
} elf_view;

static void elf_read_header(const elf64_ehdr *header) {
    serial_print("ELF Header:\n   Magic: ");

    for (size_t i = 0; i < EI_NIDENT; i++) serial_printf("%x ", header->e_ident[i]);
    serial_print("\n");

    serial_printf("   Class:                             %s\n", 
        header->e_ident[EI_CLASS] == ELFCLASS64 
            ? "ELF64" : "Unknown"
    );

    serial_printf("   Data:                              %s\n",
        header->e_ident[EI_DATA] == ELFDATA2LSB
            ? "2's complement, little endian" : "Unknown"
    );

    serial_printf("   Version:                           %s\n",
        header->e_ident[EI_VERSION] == EV_CURRENT
            ? "1 (current)" : "Unknown"
    );

    serial_printf("   OS/ABI:                            %s\n",
        header->e_ident[EI_OSABI] == ELFOSABI_NONE
            ? "UNIX - System V" : "Unknown"
    );

    serial_printf("   ABI Version:                       %s\n",
        header->e_ident[EI_ABIVERSION] == ELFOSABI_NONE
            ? "0" : "Unknown"
    );

    serial_printf("   Type:                              %s\n",
        header->e_type == ET_EXEC
            ? "EXEC (Executable file)" : "Unknown"
    );

    serial_printf("   Machine:                           %s\n",
        header->e_machine == EM_X86_64
            ? "Advanced Micro Devices X86-64" : "Unknown"
    );
    
    serial_printf(
        "   Version:                           %x\n"
        "   Entry point address:               %x\n"
        "   Start of program headers:          %u (bytes into file)\n"
        "   Start of section headers:          %u (bytes into file)\n"
        "   Flags:                             %x\n"
        "   Size of this header:               %u (bytes)\n"
        "   Size of program headers:           %u (bytes)\n"
        "   Number of program headers:         %u\n"
        "   Size of section headers:           %u (bytes)\n"
        "   Number of section headers:         %u\n"
        "   Section header string table index: %u\n", 
        header->e_version,   header->e_entry,  header->e_phoff,     header->e_shoff,
        header->e_flags,     header->e_ehsize, header->e_phentsize, header->e_phnum,
        header->e_shentsize, header->e_shnum,  header->e_shstrndx
    );
}

static int elf_validate_eheader(const elf64_ehdr *header) {
    if (header == NULL)
        return ELF_ERR_INVALID_ARG;

    if (header->e_ehsize != ELF64_HEADER_SIZE)
        return ELF_ERR_EHDR_SIZE;

    if (header->e_ident[EI_MAG00] != 0x7f ||
        header->e_ident[EI_MAG01] != 0x45 ||
        header->e_ident[EI_MAG02] != 0x4c ||
        header->e_ident[EI_MAG03] != 0x46) return ELF_ERR_IDENT_MAGIC;
    
    if (header->e_ident[EI_CLASS] != ELFCLASS64)
        return ELF_ERR_IDENT_CLASS;

    if (header->e_ident[EI_DATA] != ELFDATA2LSB)
        return ELF_ERR_IDENT_DATA;

    if (header->e_ident[EI_VERSION] != EV_CURRENT)
        return ELF_ERR_IDENT_VERSION;
    
    if (header->e_ident[EI_OSABI] != ELFOSABI_NONE)
        return ELF_ERR_IDENT_OSABI;
    
    if (header->e_ident[EI_ABIVERSION] != ELFOSABI_NONE)
        return ELF_ERR_IDENT_ABI_VERSION;

    for (uint8_t i = EI_PAD; i < EI_NIDENT; i++)
        if (header->e_ident[i] != 0x0)
            return ELF_ERR_IDENT_PADDING;

    if (header->e_type != ET_EXEC)
        return ELF_ERR_EHDR_TYPE;

    if (header->e_machine != EM_X86_64)
        return ELF_ERR_EHDR_MACHINE;

    if (header->e_version != EV_CURRENT)
        return ELF_ERR_EHDR_VERSION;
    
    return OK;
}

static int elf_validate_pheader(const uint8_t *img, uint64_t img_size, 
    const elf64_ehdr *elf_header) 
{
    if (img == NULL || elf_header == NULL)
        return ELF_ERR_INVALID_ARG;

    if (elf_header->e_phentsize != ELF64_PROGRAM_HEADER_SIZE)
        return ELF_ERR_PHDR_ENTRY_SIZE;

    uint64_t phoff     = elf_header->e_phoff;
    uint16_t phnum     = elf_header->e_phnum;
    uint16_t phentsize = elf_header->e_phentsize;
    if (phoff > img_size || phnum > (img_size - phoff) / phentsize)
        return ELF_ERR_PHDR_TABLE_RANGE;

    uint8_t  found_load_seg = false;
    uint8_t  entry_is_exec  = false;
    uint64_t entry          = elf_header->e_entry;
    const elf64_phdr *program_headers = (const elf64_phdr *)(img + phoff);

    for (uint16_t i = 0; i < phnum; i++) {
        const elf64_phdr *segment = program_headers + i;
        
        serial_printf(
            "[prog_header] img:   %x\n"
            "              phoff: %x\n"
            "              entry: %x\n"
            "              vaddr: %x\n"
            "              memsz: %x\n"
            "              flags: x=[%d], w=[%d], r=[%d]\n"
            "              start: %x\n"
            "              type:  %u\n\n", 
            img, phoff, elf_header->e_entry, segment->p_vaddr, segment->p_memsz, 
            segment->p_flags & (1UL), segment->p_flags & (2UL) ? 1 : 0,
            segment->p_flags & (4UL) ? 1 : 0,
            segment, segment->p_type
        );
        
        uint32_t type = segment->p_type;
        if (type != PT_LOAD)
            continue;

        found_load_seg = true;

        uint64_t offset = segment->p_offset;
        uint64_t filesz = segment->p_filesz;
        uint64_t vaddr  = segment->p_vaddr;
        uint64_t memsz  = segment->p_memsz;
        uint32_t flags  = segment->p_flags;

        if (filesz > memsz)
            return ELF_ERR_SEG_FILE_SIZE;
        
        // [offset, offset + filesz) must lie within the limits of the elf image
        else if (offset > img_size || filesz > img_size - offset) 
            return ELF_ERR_SEG_FILE_RANGE;

        // for now, reject empty segments
        else if (memsz == 0)
            return ELF_ERR_SEG_EMPTY;
        
        // segment should fit in permitted program region: 
        //      [USER_MIN_VIRT, USER_STACK_BOTTOM)
        if (vaddr < USER_MIN_VIRT)
            return ELF_ERR_SEG_VADDR_LOW;

        else if (vaddr > USER_STACK_BOTTOM || memsz > USER_STACK_BOTTOM - vaddr)
            return ELF_ERR_SEG_VADDR_RANGE;
        
        uint64_t segment_end = vaddr + memsz;
        if ((offset & (PAGE_SIZE - 1)) != (vaddr & (PAGE_SIZE - 1)))
            return ELF_ERR_SEG_PAGE_OFFSET;
        
        uint8_t executable = (segment->p_flags & XF_BIT) != 0;
        uint8_t writeable  = (segment->p_flags & WF_BIT) != 0;

        // executable + writeable not allowed
        if (executable && writeable)
            return ELF_ERR_SEG_WX;

        // want to check that this segment doesnt overlap with any others though they
        // are not ordered so check all prev segments
        for (uint16_t j = 0; j < i; j++) {
            const elf64_phdr *prev = program_headers + j;
            if (prev->p_type != PT_LOAD)
                continue;
            
            uint64_t prev_start = prev->p_vaddr;
            uint64_t prev_end   = prev_start + prev->p_memsz;

            if (vaddr < prev_end && prev_start < segment_end)
                return ELF_ERR_SEG_OVERLAP;
        }

        if (executable && entry >= vaddr && entry < segment_end)
            entry_is_exec = true;
    }

    if (found_load_seg != true)
        return ELF_ERR_NO_LOAD_SEGMENT;
    else if (entry_is_exec != true)
        return ELF_ERR_ENTRY_NOT_EXEC;

    return OK;
}

static int elf_parse(const uint8_t *img, uint64_t img_size, elf_view *view_out) {
    if (img == NULL || view_out == NULL)
        return ELF_ERR_INVALID_ARG;
    else if (img_size < ELF64_HEADER_SIZE)
        return ELF_ERR_IMAGE_TOO_SMALL;
    
    int rc = OK;

    const elf64_ehdr *eheader = (const elf64_ehdr *)img;
    if ((rc = elf_validate_eheader(eheader)) != OK) {
        serial_printf("[elf_validate_eheader] rc = %d\n", rc);
        return rc;
    }
    
    if ((rc = elf_validate_pheader(img, img_size, eheader)) != OK) {
        serial_printf("[elf_validate_pheader] rc = %d\n", rc);
        return rc;
    }

    elf_read_header(eheader);

    view_out->header          = eheader;
    view_out->program_headers = (const elf64_phdr *)(img + eheader->e_phoff);
    view_out->program_count   = eheader->e_phnum;
    
    return OK;
}

int elf_validate(const uint8_t *image, uint64_t image_size) {
    elf_view view;
    return elf_parse(image, image_size, &view);
}