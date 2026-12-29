#include "elf.h"

#include "drivers/serial.h"

#include "kutil/consts.h"
#include "kutil/string.h"

#include "mm/pmm.h"
#include "mm/vmm.h"

#define ELF64_HEADER_SIZE         64
#define ELF64_PROGRAM_HEADER_SIZE 56
#define ELF_MAX_MAPPED_PAGES      TASK_MAX_USER_PAGES

typedef struct {
    uint64_t phys;
    uint64_t virt;
} mapped_page;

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

/* ----------------------------------------------------------------------------------- *\
| elf_read static helper functions                                                      |
\* ----------------------------------------------------------------------------------- */

static void elf_read_header(const elf64_ehdr *header) {
    if (header == NULL) return;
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

static void elf_read_pheaders(const elf64_phdr *headers, uint16_t program_count) {
    if (headers == NULL) return;
    for (uint16_t i = 0; i < program_count; i++) {
        const elf64_phdr *header = &headers[i];
        serial_printf(
            "Program Header [%x]:\n"
            "   Type:             %u\n"
            "   Flags:            %x\n"
            "   Offset:           %x\n"
            "   Virtual Address:  %x\n"
            "   Physical Address: %x\n"
            "   File Size:        %u\n"
            "   Memory Size:      %u\n"
            "   Align:            %u\n\n",
            header,
            header->p_type,  header->p_flags,  header->p_offset, header->p_vaddr, 
            header->p_paddr, header->p_filesz, header->p_memsz,  header->p_align
        );
    }
}

/* ----------------------------------------------------------------------------------- *\
|  elf_parse static helper functions                                                    |
\* ----------------------------------------------------------------------------------- */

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
        
        uint8_t executable = (flags & XF_BIT) != 0;
        uint8_t writeable  = (flags & WF_BIT) != 0;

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

            if (page_floor(vaddr) < align_to_page(prev_end) &&
                page_floor(prev_start) < align_to_page(segment_end))
                return ELF_ERR_SEG_PAGE_OVERLAP;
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

// parse an elf file into an elf_view struct with a ptr to the elf header, program header
// array, and count of program headers
static int elf_parse(const uint8_t *img, uint64_t img_size, elf_view *view_out) {
    if (img == NULL)
        return ELF_ERR_INVALID_ARG;
    else if (img_size < ELF64_HEADER_SIZE)
        return ELF_ERR_IMAGE_TOO_SMALL;
    
    int rc = OK;

    const elf64_ehdr *eheader = (const elf64_ehdr *)img;
    if ((rc = elf_validate_eheader(eheader)) != OK)
        return rc;
    
    if ((rc = elf_validate_pheader(img, img_size, eheader)) != OK)
        return rc;

    if (view_out != NULL) {
        view_out->header          = eheader;
        view_out->program_headers = (const elf64_phdr *)(img + eheader->e_phoff);
        view_out->program_count   = eheader->e_phnum;
    }
    
    return OK;
}

/* ----------------------------------------------------------------------------------- *\
|  elf_spawn static helper functions                                                    |
\* ----------------------------------------------------------------------------------- */

// create page table entry flags for the given segment
static uint64_t elf_segment_pte_flags(uint32_t elf_flags) {
    uint64_t pte_flags = PTE_USER;

    if (elf_flags & WF_BIT)
        pte_flags |= PTE_WRITEABLE;
    
    if (!(elf_flags & XF_BIT))
        pte_flags |= PTE_NX;
    
    return pte_flags;
}

// unmap all pages allocated for this call to elf_spawn
static void elf_rollback(uint64_t *pml4, uint64_t pml4_phys, mapped_page *mapped,
    uint16_t n_mapped)
{
    for (uint16_t i = 0; i < n_mapped; i++) {
        vmm_unmap(pml4, mapped[i].virt);
        pmm_free(mapped[i].phys, 0);
    }
    vmm_destroy_user_pml4(pml4, pml4_phys);
}

// given the mapped pages and virtual address, return the physical address that it is
// mapped to.
static uint64_t elf_find_frame_for_page(const mapped_page *mapped, uint16_t n_mapped,
    uint64_t virt) 
{
    uint64_t page = page_floor(virt);
    for (uint16_t i = 0; i < n_mapped; i++) {
        if (mapped[i].virt == page)
            return mapped[i].phys;
    }

    return 0;
}

// copy bytes from segment to user virtual memory, user_virt need not be page aligned
static int elf_copy_segment(const mapped_page *mapped, uint16_t n_mapped,
    uint64_t user_virt, const uint8_t *src, uint64_t size) 
{
    while (size != 0) {
        uint64_t phys = elf_find_frame_for_page(mapped, n_mapped, user_virt);
        if (phys == 0)
            return ELF_ERR_SPAWN_CLEANUP;
        
        uint64_t page_offset   = user_virt & (PAGE_SIZE - 1);
        uint64_t bytes_in_page = PAGE_SIZE - page_offset;

        if (bytes_in_page > size)
            bytes_in_page = size;
        
        // copy image to memory
        memcpy(PHYS_TO_VIRT(phys) + page_offset, src, bytes_in_page);

        user_virt += bytes_in_page;
        src       += bytes_in_page;
        size      -= bytes_in_page;
    }

    return OK;
}

// allocate memory for a zeroed out page, map it to users virtual memory (pml4 belongs)
// to the user. virt must be page aligned.
static int elf_map_zeroed_page(uint64_t *pml4, mapped_page *mapped, uint16_t *n_mapped,
    uint64_t virt, uint64_t flags)
{
    if (*n_mapped >= ELF_MAX_MAPPED_PAGES)
        return ELF_ERR_SPAWN_TOO_MANY_PAGES;
    
    uint64_t phys = pmm_alloc(0);
    if (phys == 0)
        return ELF_ERR_SPAWN_SEG_PAGE_ALLOC;
    
    // set to zero, map it
    memset(PHYS_TO_VIRT(phys), 0, PAGE_SIZE);
    if (vmm_map(pml4, virt, phys, flags) != OK) {
        pmm_free(phys, 0);
        return ELF_ERR_SPAWN_SEG_MAP;
    }

    // record this page so elf_spawn can free it if something fails later on
    mapped[*n_mapped].phys = phys;
    mapped[*n_mapped].virt = virt;
    (*n_mapped)++;

    return OK;
}

// given a loadable segment, allocate physical memory for the segment, map the tasks
// virtual memory to the physical memory, and copy the segment into the tasks address
// space.
static int elf_map_segment(const elf64_phdr *segment, uint64_t *pml4, const uint8_t *img,
    mapped_page *mapped, uint16_t *n_mapped)
{
    int rc = OK;

    uint64_t first_page = page_floor(segment->p_vaddr);
    uint64_t last_page  = align_to_page(segment->p_vaddr + segment->p_memsz);
    uint64_t flags      = elf_segment_pte_flags(segment->p_flags);

    for (uint64_t page = first_page; page < last_page; page += PAGE_SIZE) {
        rc = elf_map_zeroed_page(
            pml4,           // user pml4
            mapped,         // mapped arr
            n_mapped,       // n pages mapped so far
            page,           // page to map
            flags           // flags
        );

        if (rc != OK)
            return rc;
    }

    rc = elf_copy_segment(
        mapped,                     // mapped arr
        *n_mapped,                  // n pages mapped so far
        segment->p_vaddr,           // find phys addr for this user virt addr
        img + segment->p_offset,    // source to copy to user mem
        segment->p_filesz           // bytes to copy
    );

    return rc;
}

// allocate physical memory for the user stack, map the stack to the allocated physical
// memory in the tasks address space.
static int elf_map_stack(uint64_t *pml4, mapped_page *mapped, uint16_t *n_mapped) {
    int rc = OK;

    for (uint64_t page = USER_STACK_BOTTOM; page < USER_STACK_TOP; page += PAGE_SIZE) {
        rc = elf_map_zeroed_page(
            pml4,                               // user pml4
            mapped,                             // mapped arr
            n_mapped,                           // n pages mapped so far
            page,                               // page to map
            PTE_USER | PTE_WRITEABLE | PTE_NX   // flags
        );

        if (rc != OK) {
            if (rc == ELF_ERR_SPAWN_SEG_PAGE_ALLOC)
                return ELF_ERR_SPAWN_STACK_PAGE_ALLOC;

            if (rc == ELF_ERR_SPAWN_SEG_MAP)
                return ELF_ERR_SPAWN_STACK_MAP;

            return rc;
        }
    }

    return rc;
}

// given top level page table, elf view, and task to output to, create a new task struct
// for the new task (i.e. set stack pointer, instruction pointer, pml4, etc). pass off to
// scheduler using task_add. new task owns this address space after this function
// returns.
static int elf_build_task(uint64_t *pml4, uint64_t pml4_phys, mapped_page *mapped,
    uint16_t n_mapped, elf_view *view, task **task_out)
{
    task *new_task = task_create(user_task_entry);
    if (new_task == NULL)
        return ELF_ERR_SPAWN_TASK_ALLOC;

    new_task->pml4      = pml4;
    new_task->pml4_phys = pml4_phys;
    new_task->user_rip  = view->header->e_entry;
    new_task->user_rsp  = USER_STACK_TOP;

    new_task->owns_user_addr_space = true;
    new_task->user_page_count      = n_mapped;

    for (uint16_t i = 0; i < n_mapped; i++) {
        new_task->user_pages[i].phys = mapped[i].phys;
        new_task->user_pages[i].virt = mapped[i].virt;
    }

    task_add(new_task);
    *task_out = new_task;

    return OK;
}

/* ----------------------------------------------------------------------------------- *\
|  public functions                                                                     |
\* ----------------------------------------------------------------------------------- */

// validate an elf header
int elf_validate(const uint8_t *image, uint64_t image_size) {
    return elf_parse(image, image_size, NULL);
}

// spawn a program described by the given elf file
int elf_spawn(const uint8_t *img, uint64_t img_size, task **task_out) {
    if (img == NULL || task_out == NULL)
        return ELF_ERR_INVALID_ARG;
    
    int rc = OK;
    elf_view view;
    *task_out = NULL;

    // parse the elf image
    rc = elf_parse(img, img_size, &view);
    if (rc != OK)
        return rc;

    uint64_t *pml4      = NULL;
    uint64_t  pml4_phys = 0;
        
    // alloc memory for user pml4
    rc = vmm_create_user_pml4(&pml4, &pml4_phys);
    if (rc != OK)
        return ELF_ERR_SPAWN_PML4_ALLOC;

    mapped_page mapped[ELF_MAX_MAPPED_PAGES];
    uint16_t    n_mapped = 0;
        
    // alloc memory for each segment and map the physical memory to virtual in the users
    // address space.
    for (uint16_t ph = 0; ph < view.program_count; ph++) {
        const elf64_phdr *segment = &(view.program_headers[ph]);

        if (segment->p_type != PT_LOAD)
            continue;

        rc = elf_map_segment(segment, pml4, img, mapped, &n_mapped);
        if (rc != OK) {
            elf_rollback(pml4, pml4_phys, mapped, n_mapped);
            return rc;
        }
    }

    // alloc memory for user process's stack and map the physical memory to virtual in
    // the users address space.
    rc = elf_map_stack(pml4, mapped, &n_mapped);
    if (rc != OK) {
        elf_rollback(pml4, pml4_phys, mapped, n_mapped);
        return rc;
    }

    // the new task owns the address space. populate its page records before task_add()
    // makes it runnable. task_reap() frees those pages after exit.
    rc = elf_build_task(pml4, pml4_phys, mapped, n_mapped, &view, task_out);
    if (rc != OK) {
        elf_rollback(pml4, pml4_phys, mapped, n_mapped);
        return rc;
    }

    return OK;
}

// given an image and an image size, parse the ELF and print out the header as well as
// its program headers
int elf_read(const uint8_t *img, uint64_t img_size) {
    if (img == NULL || img_size == 0)
        return ELF_ERR_INVALID_ARG;

    elf_view view;
    int rc = elf_parse(img, img_size, &view);
    if (rc != OK)
        return rc;

    elf_read_header(view.header);
    elf_read_pheaders(view.program_headers, view.program_count);

    return OK;
}

// given an ELF error code, return its error description
const char *elf_error_desc(int err) {
    switch (err) {
        case ELF_ERR_INVALID_ARG:
            return "Invalid argument.";
        case ELF_ERR_IMAGE_TOO_SMALL:
            return "Image is too small for an ELF header.";
        case ELF_ERR_EHDR_SIZE:
            return "ELF header reported an unexpected header size.";
        case ELF_ERR_IDENT_MAGIC:
            return "Image does not contain the magic ELF header bytes.";
        case ELF_ERR_IDENT_CLASS:
            return "The image is not an ELF64 file.";
        case ELF_ERR_IDENT_DATA:
            return "The image does not use little endian encoding.";
        case ELF_ERR_IDENT_VERSION:
            return "The ELF identification version is not supported.";
        case ELF_ERR_IDENT_OSABI:
            return "The ELF OS/ABI is unsupported by this loader.";
        case ELF_ERR_IDENT_ABI_VERSION:
            return "The ELF ABI version is unsupported by this loader.";
        case ELF_ERR_IDENT_PADDING:
            return "The padding contains non-zero bytes.";
        case ELF_ERR_EHDR_TYPE:
            return "The ELF header type is not supported.";
        case ELF_ERR_EHDR_MACHINE:
            return "The ELF is not build for x86_64.";
        case ELF_ERR_EHDR_VERSION:
            return "The ELF header version is unsupported.";
        case ELF_ERR_PHDR_ENTRY_SIZE:
            return "A program-header as an unexpected size.";
        case ELF_ERR_PHDR_TABLE_RANGE:
            return "The program-header table range extends outside the ELF image.";
        case ELF_ERR_SEG_FILE_SIZE:
            return "A loadable segment's file size exceeds its memory size.";
        case ELF_ERR_SEG_FILE_RANGE:
            return "A loadable segments file data extends outside the ELF image.";
        case ELF_ERR_SEG_EMPTY:
            return "A loadable segment has zero memory size which is unsupported.";
        case ELF_ERR_SEG_VADDR_LOW:
            return "A segment starts below the lowest allowed user virtual address.";
        case ELF_ERR_SEG_VADDR_RANGE:
            return "A segment extends beyond the allowed program region or overlaps the stack memory.";
        case ELF_ERR_SEG_PAGE_OFFSET:
            return "A segment's file offset and virtual address have different offsets within their respective pages.";
        case ELF_ERR_SEG_WX:
            return "A segment is both writable and executable.";
        case ELF_ERR_SEG_OVERLAP:
            return "Two segments overlap in their virtual byte ranges.";
        case ELF_ERR_SEG_PAGE_OVERLAP:
            return "Two segments occupy at least one of the same virtual pages.";
        case ELF_ERR_NO_LOAD_SEGMENT:
            return "The image contains no PT_LOAD segment.";
        case ELF_ERR_ENTRY_NOT_EXEC:
            return "The entry point is not within an executable PT_LOAD segment.";
        case ELF_ERR_SPAWN_PML4_ALLOC:
            return "Could not allocate new processes top level page table.";
        case ELF_ERR_SPAWN_SEG_PAGE_ALLOC:
            return "Could not allocate a physical page for a loadable segment.";
        case ELF_ERR_SPAWN_SEG_MAP:
            return "Could not map a segment page into the process's address space.";
        case ELF_ERR_SPAWN_TOO_MANY_PAGES:
            return "Loading the segment and the stack would exceed the loaders page record capacity.";
        case ELF_ERR_SPAWN_STACK_PAGE_ALLOC:
            return "Could not allocated a physical page for the stack.";
        case ELF_ERR_SPAWN_STACK_MAP:
            return "Could not map a stack page into the process's address space.";
        case ELF_ERR_SPAWN_TASK_ALLOC:
            return "Could not create the scheduler task for the process.";
        case ELF_ERR_SPAWN_CLEANUP:
            return "An internal loader bookkeeping error occurred while locating a mapped page.";
        default:
            return "Unknown error code.";
    }
}