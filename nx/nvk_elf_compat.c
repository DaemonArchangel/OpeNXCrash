/*
 * Generic fail-closed libelf ABI compatibility for the pinned Mesa NVK driver.
 * Horizon does not provide libelf. The CUDA CUBIN path is not supported.
 * Return an invalid ELF version or failure rather than fabricating ELF data.
 * Based on the Armacham-NX / ReXGlue Switch platform compatibility source.
 */
#include <stddef.h>

unsigned int elf_version(unsigned int version) { (void)version; return 0; }
void *elf_memory(char *image, size_t size) { (void)image; (void)size; return NULL; }
int elf_end(void *elf) { (void)elf; return 0; }
int elf_kind(void *elf) { (void)elf; return 0; }
void *elf64_getehdr(void *elf) { (void)elf; return NULL; }
void *elf64_getshdr(void *section) { (void)section; return NULL; }
void *elf_getscn(void *elf, size_t index) { (void)elf; (void)index; return NULL; }
void *elf_nextscn(void *elf, void *section) { (void)elf; (void)section; return NULL; }
void *elf_getdata(void *section, void *data) { (void)section; (void)data; return NULL; }
int elf_getshdrstrndx(void *elf, size_t *index) { (void)elf; if (index) *index = 0; return -1; }
char *elf_strptr(void *elf, size_t section, size_t offset) {
    (void)elf; (void)section; (void)offset; return NULL;
}
int elf_errno(void) { return 0; }
const char *elf_errmsg(int error) { (void)error; return "libelf unavailable on Horizon"; }
