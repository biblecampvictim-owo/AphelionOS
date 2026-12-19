#include "fat32.h"
#include "stdio.h"
//file made on Nov. 25 2026
extern int ata_read_sector(uint64_t lba, uint8_t* buf);
extern int ata_write_sector(uint64_t lba, const uint8_t* buf);

static fat32_fs_t g_fat32;

fat32_fs_t* g_get_fs(void){
    return &g_fat32;
}

void init_filesystems(void) {
    if (fat32_init(&g_fat32, 0, ata_read_sector, ata_write_sector) == 0) {
        fat32_shell_init(&g_fat32);
        printf("FAT32 mounted.\n");
    }
    else {
        printf("No FAT32 volume found.\n");
    }
}