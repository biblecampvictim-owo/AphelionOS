#ifndef FAT32_H
#define FAT32_H

#include <stdint.h>
#include <stddef.h>
//file made on Nov. 25 2026
#define FAT32_SECTOR_SIZE 512
#define FAT32_MAX_PATH    128

#define FAT32_ATTR_READ_ONLY 0x01
#define FAT32_ATTR_HIDDEN    0x02
#define FAT32_ATTR_SYSTEM    0x04
#define FAT32_ATTR_VOLUME_ID 0x08
#define FAT32_ATTR_DIRECTORY 0x10
#define FAT32_ATTR_ARCHIVE   0x20
#define FAT32_ATTR_LFN       0x0F

#define FAT32_EOC_MIN 0x0FFFFFF8U

typedef int (*fat32_sector_read_fn)(uint64_t lba, uint8_t* buf);
typedef int (*fat32_sector_write_fn)(uint64_t lba, const uint8_t* buf);

typedef struct {
    int mounted;
    fat32_sector_read_fn read_sector;
    fat32_sector_write_fn write_sector;
    uint16_t bytes_per_sector;
    uint8_t sectors_per_cluster;
    uint32_t cluster_size;
    uint16_t reserved_sectors;
    uint8_t num_fats;
    uint32_t fat_size_sectors;
    uint32_t root_cluster;
    uint64_t fat_start_lba;
    uint64_t data_start_lba;
    uint64_t partition_lba;
    uint32_t total_clusters;
    uint32_t cwd_cluster;
    char cwd_path[FAT32_MAX_PATH];
} fat32_fs_t;

const char* fat32_pwd(fat32_fs_t* fs);
const char* fat32_current_path(void);

int fat32_init(fat32_fs_t* fs, uint32_t partition_lba, fat32_sector_read_fn rfn, fat32_sector_write_fn wfn);
int fat32_cd(fat32_fs_t* fs, const char* path);
int fat32_mkdir(fat32_fs_t* fs, const char* name);
int fat32_read_file(fat32_fs_t* fs, const char* name, char* out_buf, size_t max_len, size_t* out_read);
int fat32_write_file(fat32_fs_t* fs, const char* name, const char* data, size_t len);
int fat32_ls(fat32_fs_t* fs);
int fat32_rm(fat32_fs_t* fs, const char* name);
int fat32_rmdir(fat32_fs_t* fs, const char* name);
void init_filesystems(void);
void cmd_read(const char* args);
void cmd_write(const char* args);
void cmd_cd(const char* args);
void cmd_mkdir(const char* args);
void cmd_ls(void);
void cmd_pwd(void);
void cmd_rm(const char* args);
void cmd_rmdir(const char* args);
void fat32_shell_init(fat32_fs_t* fs);
fat32_fs_t* g_get_fs(void);

#endif