#include "fat32.h"
#include "stdio.h"
#include "string.h"

//This driver was created on Nov 25. 2026

#define FAT32_MAX_CLUSTER_BYTES 4096
#define FAT32_MAX_LFN_LEN       255

//No joking around anymore as this shit is hard
typedef struct __attribute__((packed)) {
    uint8_t  jmp_boot[3];
    uint8_t  oem_name[8];
    uint16_t bytes_per_sector;
    uint8_t  sectors_per_cluster;
    uint16_t reserved_sectors;
    uint8_t  num_fats;
    uint16_t root_entry_count;
    uint16_t total_sectors_16;
    uint8_t  media_type;
    uint16_t fat_size_16;
    uint16_t sectors_per_track;
    uint16_t num_heads;
    uint32_t hidden_sectors;
    uint32_t total_sectors_32;
    uint32_t fat_size_32;
    uint16_t ext_flags;
    uint16_t fs_version;
    uint32_t root_cluster;
    uint16_t fs_info;
    uint16_t backup_boot_sector;
    uint8_t  reserved[12];
    uint8_t  drive_number;
    uint8_t  reserved1;
    uint8_t  boot_sig;
    uint32_t volume_id;
    uint8_t  volume_label[11];
    uint8_t  fs_type[8];
} fat32_bpb_t;

typedef struct __attribute__((packed)) {
    char     name[8];
    char     ext[3];
    uint8_t  attr;
    uint8_t  nt_res;
    uint8_t  crt_time_tenth;
    uint16_t crt_time;
    uint16_t crt_date;
    uint16_t lst_acc_date;
    uint16_t fst_clus_hi;
    uint16_t wrt_time;
    uint16_t wrt_date;
    uint16_t fst_clus_lo;
    uint32_t file_size;
} fat32_dir_entry_t;

typedef struct __attribute__((packed)) {
    uint8_t  order;
    uint16_t name1[5];
    uint8_t  attr;
    uint8_t  type;
    uint8_t  checksum;
    uint16_t name2[6];
    uint16_t fst_clus_lo;
    uint16_t name3[2];
} fat32_lfn_entry_t;

static fat32_fs_t* g_fs = NULL;
static uint8_t g_cluster_buf[FAT32_MAX_CLUSTER_BYTES];
static uint8_t g_sector_buf[FAT32_SECTOR_SIZE];

static char f32_tolower(char c){
    if(c >= 'A' && c <= 'Z'){
        return (char)(c - 'A' + 'a');
    }
    return c;
}

static char f32_toupper(char c){
    if(c >= 'a' && c <= 'z'){
        return (char)(c - 'a' + 'A');
    }
    return c;
}
//this is to check case sensitivity. Cant forget this 
static int str_eq_ci(const char* a, const char* b){
    while(*a && *b){
        if(f32_tolower(*a) != f32_tolower(*b)){
            return 0;
        }
        a++;
        b++;
    }
    return *a == '\0' && *b == '\0';
}
//lfn = long filename
static uint8_t lfn_checksum(const fat32_dir_entry_t* sfn){
    const uint8_t* p = (const uint8_t*)sfn->name;
    uint8_t sum = 0;
    for(int i = 11; i != 0; i--){
        sum = (uint8_t)(((sum & 1U) ? 0x80U : 0U) + (sum >> 1) + *p++);
    }
    return sum;
}

static uint32_t cluster_to_lba(fat32_fs_t* fs, uint32_t cluster){
    return fs->data_start_lba + (cluster - 2U) * (uint32_t)fs->sectors_per_cluster;
}

static uint32_t entry_cluster(const fat32_dir_entry_t* e){
    return ((uint32_t)e->fst_clus_hi << 16) | (uint32_t)e->fst_clus_lo;
}

static void entry_set_cluster(fat32_dir_entry_t* e, uint32_t cluster){
    e->fst_clus_hi = (uint16_t)((cluster >> 16) & 0xFFFFU);
    e->fst_clus_lo = (uint16_t)(cluster & 0xFFFFU);
}

static int read_cluster(fat32_fs_t* fs, uint32_t cluster, uint8_t* buf){
    uint32_t lba = cluster_to_lba(fs, cluster);
    for(uint8_t s = 0; s < fs->sectors_per_cluster; s++){
        if(fs->read_sector(lba + s, buf + (size_t)s * fs->bytes_per_sector) != 0){
            return -1;
        }
    }
    return 0;
}

static int write_cluster(fat32_fs_t* fs, uint32_t cluster, const uint8_t* buf){
    uint32_t lba = cluster_to_lba(fs, cluster);
    for(uint8_t s = 0; s < fs->sectors_per_cluster; s++){
        if(fs->write_sector(lba + s, buf + (size_t)s * fs->bytes_per_sector) != 0){
            return -1;
        }
    }
    return 0;
}

static uint32_t fat_get_next(fat32_fs_t* fs, uint32_t cluster){
    uint32_t fat_offset = cluster * 4U;
    uint32_t fat_sec = fs->fat_start_lba + (fat_offset / fs->bytes_per_sector);
    uint32_t ent_offset = fat_offset % fs->bytes_per_sector;
    if(fs->read_sector(fat_sec, g_sector_buf) != 0){
        return FAT32_EOC_MIN;
    }
    uint32_t val;
    memcpy(&val, g_sector_buf + ent_offset, sizeof(uint32_t));
    return val & 0x0FFFFFFFU;
}

static int fat_set_entry(fat32_fs_t* fs, uint32_t cluster, uint32_t val){
    uint32_t fat_offset = cluster * 4U;
    uint32_t ent_offset = fat_offset % fs->bytes_per_sector;
    uint32_t masked = val & 0x0FFFFFFFU;
    for(uint8_t f = 0; f < fs->num_fats; f++){
        uint32_t fat_sec = fs->fat_start_lba + (uint32_t)f * fs->fat_size_sectors + (fat_offset / fs->bytes_per_sector);
        if(fs->read_sector(fat_sec, g_sector_buf) != 0){
            return -1;
        }
        uint32_t old_val;
        memcpy(&old_val, g_sector_buf + ent_offset, sizeof(uint32_t));
        uint32_t new_val = (old_val & 0xF0000000U) | masked;
        memcpy(g_sector_buf + ent_offset, &new_val, sizeof(uint32_t));
        if(fs->write_sector(fat_sec, g_sector_buf) != 0){
            return -1;
        }
    }
    return 0;
}

static uint32_t fat_alloc_cluster(fat32_fs_t* fs, uint32_t prev_cluster){
    for(uint32_t c = 2U; c < fs->total_clusters + 2U; c++){
        if(fat_get_next(fs, c) == 0U){
            if(fat_set_entry(fs, c, 0x0FFFFFFFU) != 0){
                return 0U;
            }
            if(prev_cluster >= 2U){
                if(fat_set_entry(fs, prev_cluster, c) != 0){
                    return 0U;
                }
            }
            memset(g_cluster_buf, 0, fs->cluster_size);
            if(write_cluster(fs, c, g_cluster_buf) != 0){
                return 0U;
            }
            return c;
        }
    }
    return 0U;
}

static int fat_free_chain(fat32_fs_t* fs, uint32_t start_cluster){
    uint32_t curr = start_cluster;
    while(curr >= 2U && curr < FAT32_EOC_MIN){
        uint32_t next = fat_get_next(fs, curr);
        if(fat_set_entry(fs, curr, 0U) != 0){
            return -1;
        }
        curr = next;
    }
    return 0;
}

static int is_valid_sfn_char(char c){
    if(c < 0x20 || c == '"' || c == '*' || c == '+' || c == ',' ||
        c == '/' || c == ':' || c == ';' || c == '<' || c == '=' ||
        c == '>' || c == '?' || c == '[' || c == '\\' || c == ']' || c == '|'){
        return 0;
    }
    return 1;
}

static int parse_83_name(const char* input, char out_name[8], char out_ext[3]){
    memset(out_name, ' ', 8);
    memset(out_ext, ' ', 3);
    if(!input || input[0] == '\0'){
        return -1;
    }
    if(strcmp(input, ".") == 0){
        out_name[0] = '.';
        return 0;
    }
    if(strcmp(input, "..") == 0){
        out_name[0] = '.';
        out_name[1] = '.';
        return 0;
    }

    int i = 0;
    int ni = 0;
    while(input[i] && input[i] != '.'){
        if(ni >= 8 || !is_valid_sfn_char(input[i])){
            return -1;
        }
        out_name[ni++] = f32_toupper(input[i++]);
    }
    if(ni == 0){
        return -1;
    }
    if(input[i] == '.'){
        i++;
        int ei = 0;
        while(input[i]){
            if(input[i] == '.' || ei >= 3 || !is_valid_sfn_char(input[i])){
                return -1;
            }
            out_ext[ei++] = f32_toupper(input[i++]);
        }
    }
    return 0;
}

static int needs_lfn(const char* name){
    if(!name || strcmp(name, ".") == 0 || strcmp(name, "..") == 0){
        return 0;
    }
    int base_len = 0;
    int ext_len = 0;
    int dots = 0;
    for(int i = 0; name[i]; i++){
        char c = name[i];
        if(c == '.'){
            dots++;
            if(dots > 1){
                return 1;
            }
        } else {
            if(c >= 'a' && c <= 'z'){
                return 1;
            }
            if(!is_valid_sfn_char(c) || c == ' '){
                return 1;
            }
            if(dots == 0){
                base_len++;
            } else {
                ext_len++;
            }
        }
    }
    if(base_len == 0 || base_len > 8 || ext_len > 3){
        return 1;
    }
    return 0;
}

static void sfn_to_display(const fat32_dir_entry_t* e, char* out, size_t max_len){
    size_t pos = 0;
    for(int i = 0; i < 8 && pos + 1 < max_len; i++){
        if(e->name[i] != ' '){
            out[pos++] = f32_tolower(e->name[i]);
        }
    }
    int ext_len = 0;
    for(int i = 0; i < 3; i++){
        if(e->ext[i] != ' '){
            ext_len++;
        }
    }
    if(ext_len > 0 && pos + 1 < max_len){
        out[pos++] = '.';
        for(int i = 0; i < 3 && pos + 1 < max_len; i++){
            if(e->ext[i] != ' '){
                out[pos++] = f32_tolower(e->ext[i]);
            }
        }
    }
    out[pos] = '\0';
}

static void lfn_extract_slice(const fat32_lfn_entry_t* lfn, uint16_t dst[13]){
    for(int i = 0; i < 5; i++){
        dst[i] = lfn->name1[i];
    }
    for(int i = 0; i < 6; i++){
        dst[5 + i] = lfn->name2[i];
    }
    for(int i = 0; i < 2; i++){
        dst[11 + i] = lfn->name3[i];
    }
}

static void lfn_set_slice(fat32_lfn_entry_t* lfn, const uint16_t src[13]){
    for(int i = 0; i < 5; i++){
        lfn->name1[i] = src[i];
    }
    for(int i = 0; i < 6; i++){
        lfn->name2[i] = src[5 + i];
    }
    for(int i = 0; i < 2; i++){
        lfn->name3[i] = src[11 + i];
    }
}

static int find_entry_in_dir(
    fat32_fs_t* fs,
    uint32_t dir_cluster,
    const char* target,
    fat32_dir_entry_t* out_entry,
    uint32_t* out_cluster,
    uint32_t* out_offset,
    uint32_t* out_span_start_cluster,
    uint32_t* out_span_start_offset,
    uint32_t* out_span_count
){
    uint32_t entries_per_cluster = fs->cluster_size / sizeof(fat32_dir_entry_t);
    uint32_t curr = dir_cluster;

    char lfn_chars[FAT32_MAX_LFN_LEN + 1];
    uint8_t lfn_expected_csum = 0;
    int lfn_valid = 0;
    int lfn_next_seq = 0;

    uint32_t span_clusters[32];
    uint32_t span_offsets[32];
    uint32_t span_len = 0;

    char sfn8[8], sfe3[3];
    int has_sfn = (parse_83_name(target, sfn8, sfe3) == 0);

    while(curr >= 2U && curr < FAT32_EOC_MIN){
        if(read_cluster(fs, curr, g_cluster_buf) != 0){
            return -1;
        }
        fat32_dir_entry_t* entries = (fat32_dir_entry_t*)g_cluster_buf;
        for(uint32_t idx = 0; idx < entries_per_cluster; idx++){
            uint8_t first = (uint8_t)entries[idx].name[0];
            uint32_t off = idx * sizeof(fat32_dir_entry_t);

            if(first == 0x00U){
                return -1;
            }
            if(first == 0xE5U){
                lfn_valid = 0;
                span_len = 0;
                continue;
            }
            if(entries[idx].attr == FAT32_ATTR_LFN){
                const fat32_lfn_entry_t* lfn = (const fat32_lfn_entry_t*)&entries[idx];
                int is_last = (lfn->order & 0x40U) != 0;
                int seq = (int)(lfn->order & 0x3FU);
                if(seq < 1 || seq > 20){
                    lfn_valid = 0;
                    span_len = 0;
                    continue;
                }
                if(is_last){
                    memset(lfn_chars, 0, sizeof(lfn_chars));
                    lfn_expected_csum = lfn->checksum;
                    lfn_valid = 1;
                    lfn_next_seq = seq;
                    span_len = 0;
                } else if(!lfn_valid || seq != lfn_next_seq || lfn->checksum != lfn_expected_csum){
                    lfn_valid = 0;
                    span_len = 0;
                    continue;
                }

                if(span_len < 32U){
                    span_clusters[span_len] = curr;
                    span_offsets[span_len] = off;
                    span_len++;
                }

                uint16_t slice[13];
                lfn_extract_slice(lfn, slice);
                size_t base_idx = (size_t)(seq - 1) * 13U;
                for(int k = 0; k < 13 && base_idx + (size_t)k < FAT32_MAX_LFN_LEN; k++){
                    uint16_t wc = slice[k];
                    if(wc == 0x0000U || wc == 0xFFFFU){
                        break;
                    }
                    lfn_chars[base_idx + (size_t)k] = (wc < 0x80U) ? (char)wc : '?';
                }
                lfn_next_seq--;
                continue;
            }

            if(entries[idx].attr & FAT32_ATTR_VOLUME_ID){
                lfn_valid = 0;
                span_len = 0;
                continue;
            }

            if(span_len < 32U){
                span_clusters[span_len] = curr;
                span_offsets[span_len] = off;
                span_len++;
            }

            int matched = 0;
            if(lfn_valid && lfn_next_seq == 0 && lfn_checksum(&entries[idx]) == lfn_expected_csum){
                if(str_eq_ci(lfn_chars, target)){
                    matched = 1;
                }
            }
            if(!matched && has_sfn){
                if(memcmp(entries[idx].name, sfn8, 8) == 0 && memcmp(entries[idx].ext, sfe3, 3) == 0){
                    matched = 1;
                }
            }

            if(matched){
                if(out_entry){
                    *out_entry = entries[idx];
                }
                if(out_cluster){
                    *out_cluster = curr;
                }
                if(out_offset){
                    *out_offset = off;
                }
                if(out_span_start_cluster){
                    *out_span_start_cluster = span_clusters[0];
                }
                if(out_span_start_offset){
                    *out_span_start_offset = span_offsets[0];
                }
                if(out_span_count){
                    *out_span_count = span_len;
                }
                return 0;
            }

            lfn_valid = 0;
            span_len = 0;
        }
        curr = fat_get_next(fs, curr);
    }
    return -1;
}

static int alloc_contiguous_dir_slots(
    fat32_fs_t* fs,
    uint32_t dir_cluster,
    uint32_t needed_slots,
    uint32_t out_clusters[],
    uint32_t out_offsets[]
){
    uint32_t entries_per_cluster = fs->cluster_size / sizeof(fat32_dir_entry_t);
    uint32_t curr = dir_cluster;
    uint32_t last = dir_cluster;
    uint32_t run = 0;

    while(curr >= 2U && curr < FAT32_EOC_MIN){
        last = curr;
        if(read_cluster(fs, curr, g_cluster_buf) != 0){
            return -1;
        }
        fat32_dir_entry_t* entries = (fat32_dir_entry_t*)g_cluster_buf;
        for(uint32_t idx = 0; idx < entries_per_cluster; idx++){
            uint8_t first = (uint8_t)entries[idx].name[0];
            if(first == 0x00U || first == 0xE5U){
                out_clusters[run] = curr;
                out_offsets[run] = idx * sizeof(fat32_dir_entry_t);
                run++;
                if(run == needed_slots){
                    return 0;
                }
            } else {
                run = 0;
            }
        }
        curr = fat_get_next(fs, curr);
    }

    while(run < needed_slots){
        uint32_t new_clus = fat_alloc_cluster(fs, last);
        if(new_clus < 2U){
            return -1;
        }
        last = new_clus;
        for(uint32_t idx = 0; idx < entries_per_cluster && run < needed_slots; idx++){
            out_clusters[run] = new_clus;
            out_offsets[run] = idx * sizeof(fat32_dir_entry_t);
            run++;
        }
    }
    return 0;
}
//I hope terry is proud
static int write_dir_entry_at(
    fat32_fs_t* fs,
    uint32_t cluster,
    uint32_t offset,
    const fat32_dir_entry_t* entry
){
    if(read_cluster(fs, cluster, g_cluster_buf) != 0){
        return -1;
    }
    memcpy(g_cluster_buf + offset, entry, sizeof(fat32_dir_entry_t));
    return write_cluster(fs, cluster, g_cluster_buf);
}

static int make_short_alias(fat32_fs_t* fs, uint32_t dir_cluster, const char* long_name, char out_name[8], char out_ext[3]){
    char base[8];
    char ext[3];
    memset(base, ' ', 8);
    memset(ext, ' ', 3);

    const char* dot = NULL;
    for(const char* p = long_name; *p; p++){
        if(*p == '.'){
            dot = p;
        }
    }

    int bi = 0;
    const char* end_base = dot ? dot : (long_name + strlen(long_name));
    for(const char* p = long_name; p < end_base && bi < 6; p++){
        char c = f32_toupper(*p);
        if(c != ' ' && c != '.' && is_valid_sfn_char(c)){
            base[bi++] = c;
        }
    }
    if(bi == 0){
        base[0] = 'F';
        bi = 1;
    }

    if(dot && dot[1] != '\0'){
        int ei = 0;
        for(const char* p = dot + 1; *p && ei < 3; p++){
            char c = f32_toupper(*p);
            if(c != ' ' && c != '.' && is_valid_sfn_char(c)){
                ext[ei++] = c;
            }
        }
    }

    for(int num = 1; num <= 99; num++){
        char cand[8];
        memcpy(cand, base, 8);
        int tilde_pos = (bi < 6) ? bi : 6;
        if(tilde_pos > 5){
            tilde_pos = 5;
        }
        cand[tilde_pos] = '~';
        if(num < 10){
            cand[tilde_pos + 1] = (char)('0' + num);
        } else {
            cand[tilde_pos + 1] = (char)('0' + (num / 10));
            cand[tilde_pos + 2] = (char)('0' + (num % 10));
        }
        if(find_entry_in_dir(fs, dir_cluster, cand, NULL, NULL, NULL, NULL, NULL, NULL) != 0){
            char probe[13];
            int k = 0;
            for(int i = 0; i < 8; i++){
                if(cand[i] != ' '){
                    probe[k++] = cand[i];
                }
            }
            int has_e = 0;
            for(int i = 0; i < 3; i++){
                if(ext[i] != ' '){
                    has_e = 1;
                }
            }
            if(has_e){
                probe[k++] = '.';
                for(int i = 0; i < 3; i++){
                    if(ext[i] != ' '){
                        probe[k++] = ext[i];
                    }
                }
            }
            probe[k] = '\0';
            if(find_entry_in_dir(fs, dir_cluster, probe, NULL, NULL, NULL, NULL, NULL, NULL) != 0){
                memcpy(out_name, cand, 8);
                memcpy(out_ext, ext, 3);
                return 0;
            }
        }
    }
    return -1;
}

static int prepare_dir_entry(
    fat32_fs_t* fs,
    uint32_t dir_cluster,
    const char* name,
    uint8_t attr,
    uint32_t first_cluster,
    uint32_t file_size,
    uint32_t* out_sfn_cluster,
    uint32_t* out_sfn_offset
){
    size_t nlen = strlen(name);
    if(nlen == 0 || nlen > FAT32_MAX_LFN_LEN){
        return -1;
    }

    int use_lfn = needs_lfn(name);
    char n8[8], e3[3];
    if(use_lfn){
        if(make_short_alias(fs, dir_cluster, name, n8, e3) != 0){
            return -1;
        }
    } else {
        if(parse_83_name(name, n8, e3) != 0){
            return -1;
        }
    }

    fat32_dir_entry_t sfn;
    memset(&sfn, 0, sizeof(sfn));
    memcpy(sfn.name, n8, 8);
    memcpy(sfn.ext, e3, 3);
    sfn.attr = attr;
    entry_set_cluster(&sfn, first_cluster);
    sfn.file_size = file_size;

    uint32_t lfn_count = use_lfn ? (uint32_t)((nlen + 12U) / 13U) : 0U;
    uint32_t total_slots = lfn_count + 1U;
    uint32_t slot_clusters[32];
    uint32_t slot_offsets[32];

    if(alloc_contiguous_dir_slots(fs, dir_cluster, total_slots, slot_clusters, slot_offsets) != 0){
        return -1;
    }

    if(use_lfn){
        uint8_t csum = lfn_checksum(&sfn);
        for(uint32_t s = 0; s < lfn_count; s++){
            uint32_t seq = lfn_count - s;
            uint16_t slice[13];
            size_t base_idx = (size_t)(seq - 1U) * 13U;
            for(int k = 0; k < 13; k++){
                size_t ci = base_idx + (size_t)k;
                if(ci < nlen){
                    slice[k] = (uint16_t)(uint8_t)name[ci];
                } else if(ci == nlen){
                    slice[k] = 0x0000U;
                } else {
                    slice[k] = 0xFFFFU;
                }
            }

            fat32_lfn_entry_t lfn;
            memset(&lfn, 0, sizeof(lfn));
            lfn.order = (uint8_t)(seq | ((s == 0U) ? 0x40U : 0U));
            lfn.attr = FAT32_ATTR_LFN;
            lfn.type = 0;
            lfn.checksum = csum;
            lfn.fst_clus_lo = 0;
            lfn_set_slice(&lfn, slice);

            if(write_dir_entry_at(fs, slot_clusters[s], slot_offsets[s], (const fat32_dir_entry_t*)&lfn) != 0){
                return -1;
            }
        }
    }

    uint32_t sfn_idx = total_slots - 1U;
    if(write_dir_entry_at(fs, slot_clusters[sfn_idx], slot_offsets[sfn_idx], &sfn) != 0){
        return -1;
    }

    if(out_sfn_cluster){
        *out_sfn_cluster = slot_clusters[sfn_idx];
    }
    if(out_sfn_offset){
        *out_sfn_offset = slot_offsets[sfn_idx];
    }
    return 0;
}

static int mark_entries_deleted(fat32_fs_t* fs, uint32_t start_cluster, uint32_t start_offset, uint32_t count)
{
    uint32_t entries_per_cluster = fs->cluster_size / sizeof(fat32_dir_entry_t);
    uint32_t curr = start_cluster;
    uint32_t idx  = start_offset / sizeof(fat32_dir_entry_t);

    uint32_t remaining = count;
    while(curr >= 2U && curr < FAT32_EOC_MIN && remaining > 0U){
        if(read_cluster(fs, curr, g_cluster_buf) != 0){
            return -1;
        }
        fat32_dir_entry_t* entries = (fat32_dir_entry_t*)g_cluster_buf;
        uint32_t changed = 0;

        while(idx < entries_per_cluster && remaining > 0U){
            entries[idx].name[0] = (char)0xE5;
            idx++;
            remaining--;
            changed = 1;
        }

        if(changed && write_cluster(fs, curr, g_cluster_buf) != 0){
            return -1;
        }

        if(remaining == 0U){
            break;
        }
        curr = fat_get_next(fs, curr);
        idx = 0;
    }

    return (remaining == 0U) ? 0 : -1;
}

static int dir_is_empty(fat32_fs_t* fs, uint32_t dir_cluster){
    if(dir_cluster < 2U || dir_cluster >= FAT32_EOC_MIN){
        return 1;
    }
    uint32_t entries_per_cluster = fs->cluster_size / sizeof(fat32_dir_entry_t);
    uint32_t curr = dir_cluster;

    while(curr >= 2U && curr < FAT32_EOC_MIN){
        if(read_cluster(fs, curr, g_cluster_buf) != 0){
            return -1;
        }
        fat32_dir_entry_t* entries = (fat32_dir_entry_t*)g_cluster_buf;
        for(uint32_t i = 0; i < entries_per_cluster; i++){
            uint8_t first = (uint8_t)entries[i].name[0];
            if(first == 0x00U){
                return 1;
            }
            if(first == 0xE5U){
                continue;
            }
            if(entries[i].attr == FAT32_ATTR_LFN){
                continue;
            }
            if(entries[i].attr & FAT32_ATTR_VOLUME_ID){
                continue;
            }
            if(entries[i].name[0] == '.'){
                char rest0 = entries[i].name[1];
                char rest1 = entries[i].name[2];
                if((rest0 == ' ' && rest1 == ' ') ||
                   (rest0 == '.' && rest1 == ' ')){
                    continue;
                }
            }
            return 0;
        }
        curr = fat_get_next(fs, curr);
    }
    return 1;
}

int fat32_init( fat32_fs_t* fs, uint32_t partition_lba, fat32_sector_read_fn rfn, fat32_sector_write_fn wfn){
    if(!fs || !rfn){
        return -1;
    }
    memset(fs, 0, sizeof(fat32_fs_t));
    fs->partition_lba = partition_lba;
    fs->read_sector = rfn;
    fs->write_sector = wfn;

    if(fs->read_sector(partition_lba, g_sector_buf) != 0){
        return -1;
    }

    fat32_bpb_t bpb;
    memcpy(&bpb, g_sector_buf, sizeof(fat32_bpb_t));

    if(bpb.bytes_per_sector != FAT32_SECTOR_SIZE || bpb.sectors_per_cluster == 0 || bpb.fat_size_32 == 0){
        return -1;
    }
    //pointer party
    fs->bytes_per_sector = bpb.bytes_per_sector;
    fs->sectors_per_cluster = bpb.sectors_per_cluster;
    fs->cluster_size = (uint32_t)fs->bytes_per_sector * (uint32_t)fs->sectors_per_cluster;
    if(fs->cluster_size > FAT32_MAX_CLUSTER_BYTES){
        return -1;
    }

    fs->reserved_sectors = bpb.reserved_sectors;
    fs->num_fats = bpb.num_fats;
    fs->fat_size_sectors = bpb.fat_size_32;
    fs->root_cluster = bpb.root_cluster;
    fs->fat_start_lba = partition_lba + (uint32_t)fs->reserved_sectors;
    fs->data_start_lba = fs->fat_start_lba + (uint32_t)fs->num_fats * fs->fat_size_sectors;

    uint32_t total_sectors = (bpb.total_sectors_16 != 0) ? (uint32_t)bpb.total_sectors_16 : bpb.total_sectors_32;
    if(total_sectors == 0){
        return -1;
    }
    uint32_t fat_plus_reserved = (uint32_t)fs->reserved_sectors + (uint32_t)fs->num_fats * fs->fat_size_sectors;
    if(total_sectors <= fat_plus_reserved){
        return -1;
    }
    uint32_t data_sectors = total_sectors - fat_plus_reserved;
    fs->total_clusters = data_sectors / (uint32_t)fs->sectors_per_cluster;
    if(fs->total_clusters == 0){
        return -1;
    }

    fs->cwd_cluster = fs->root_cluster;
    strcpy(fs->cwd_path, "/");
    fs->mounted = 1;
    return 0;
}

int fat32_cd(fat32_fs_t* fs, const char* path){
    if(!fs || !fs->mounted || !path || path[0] == '\0'){
        return -1;
    }

    uint32_t curr_cluster = fs->cwd_cluster;
    char tmp_path[FAT32_MAX_PATH];
    strcpy(tmp_path, fs->cwd_path);

    const char* p = path;
    if(p[0] == '/'){
        curr_cluster = fs->root_cluster;
        strcpy(tmp_path, "/");
        while(*p == '/'){
            p++;
        }
        if(*p == '\0'){
            fs->cwd_cluster = curr_cluster;
            strcpy(fs->cwd_path, tmp_path);
            return 0;
        }
    }

    char seg[128];
    while(*p){
        size_t si = 0;
        while(*p && *p != '/'){
            if(si >= sizeof(seg) - 1){
                return -1;
            }
            seg[si++] = *p++;
        }
        seg[si] = '\0';
        while(*p == '/'){
            p++;
        }

        if(strcmp(seg, ".") == 0){
            continue;
        }

        fat32_dir_entry_t ent;
        if(find_entry_in_dir(fs, curr_cluster, seg, &ent, NULL, NULL, NULL, NULL, NULL) != 0){
            return -1;
        }
        if(!(ent.attr & FAT32_ATTR_DIRECTORY)){
            return -1;
        }

        uint32_t next_clus = entry_cluster(&ent);
        if(next_clus == 0U && strcmp(seg, "..") == 0){
            next_clus = fs->root_cluster;
        }
        curr_cluster = next_clus;

        if(strcmp(seg, "..") == 0){
            size_t len = strlen(tmp_path);
            if(len > 1){
                while(len > 1 && tmp_path[len - 1] != '/'){
                    len--;
                }
                if(len > 1){
                    tmp_path[len - 1] = '\0';
                } else {
                    tmp_path[1] = '\0';
                }
            }
        } else {
            size_t len = strlen(tmp_path);
            size_t slen = strlen(seg);
            if(len == 1 && tmp_path[0] == '/'){
                if(1 + slen < FAT32_MAX_PATH){
                    strcpy(tmp_path + 1, seg);
                }
            } else if(len + 1 + slen < FAT32_MAX_PATH){
                tmp_path[len] = '/';
                strcpy(tmp_path + len + 1, seg);
            }
        }
    }

    fs->cwd_cluster = curr_cluster;
    strcpy(fs->cwd_path, tmp_path);
    return 0;
}

int fat32_mkdir(fat32_fs_t* fs, const char* name){
    if(!fs || !fs->mounted || !fs->write_sector || !name || name[0] == '\0'){
        return -1;
    }
    if(name[0] == '/'){
        name++;
    }
    if(name[0] == '\0' || strcmp(name, ".") == 0 || strcmp(name, "..") == 0){
        return -1;
    }
    if(find_entry_in_dir(fs, fs->cwd_cluster, name, NULL, NULL, NULL, NULL, NULL, NULL) == 0){
        return -1;
    }

    uint32_t new_clus = fat_alloc_cluster(fs, 0U);
    if(new_clus < 2U){
        return -1;
    }

    memset(g_cluster_buf, 0, fs->cluster_size);
    fat32_dir_entry_t* dot_entries = (fat32_dir_entry_t*)g_cluster_buf;

    memset(&dot_entries[0], 0, sizeof(fat32_dir_entry_t));
    memset(dot_entries[0].name, ' ', 8);
    memset(dot_entries[0].ext, ' ', 3);
    dot_entries[0].name[0] = '.';
    dot_entries[0].attr = FAT32_ATTR_DIRECTORY;
    entry_set_cluster(&dot_entries[0], new_clus);

    memset(&dot_entries[1], 0, sizeof(fat32_dir_entry_t));
    memset(dot_entries[1].name, ' ', 8);
    memset(dot_entries[1].ext, ' ', 3);
    dot_entries[1].name[0] = '.';
    dot_entries[1].name[1] = '.';
    dot_entries[1].attr = FAT32_ATTR_DIRECTORY;
    uint32_t parent_clus = (fs->cwd_cluster == fs->root_cluster) ? 0U : fs->cwd_cluster;
    entry_set_cluster(&dot_entries[1], parent_clus);

    if(write_cluster(fs, new_clus, g_cluster_buf) != 0){
        fat_free_chain(fs, new_clus);
        return -1;
    }

    if(prepare_dir_entry(fs, fs->cwd_cluster, name, FAT32_ATTR_DIRECTORY, new_clus, 0U, NULL, NULL) != 0){
        fat_free_chain(fs, new_clus);
        return -1;
    }

    return 0;
}

int fat32_rm(fat32_fs_t* fs, const char* name){
    if(!fs || !fs->mounted || !fs->write_sector || !name || name[0] == '\0'){
        return -1;
    }
    if(name[0] == '/'){
        name++;
    }
    if(name[0] == '\0' || strcmp(name, ".") == 0 || strcmp(name, "..") == 0){
        return -1;
    }

    fat32_dir_entry_t ent;
    uint32_t span_start_cluster = 0, span_start_offset = 0, span_count = 0;
    //yo who be writing if statements in chile??
    //the joke is that chile is long and the if statement is long get it ? ha ha ha ha
    //okay that wasnnt funny
    if(find_entry_in_dir(fs, fs->cwd_cluster, name, &ent, NULL, NULL, &span_start_cluster, &span_start_offset, &span_count) != 0){
        return -1;
    }
    if(ent.attr & FAT32_ATTR_DIRECTORY){
        return -1;
    }
    if(ent.attr & FAT32_ATTR_READ_ONLY){
        return -1;
    }
    if(span_count == 0U){
        return -1;
    }

    uint32_t first = entry_cluster(&ent);
    if(first >= 2U){
        if(fat_free_chain(fs, first) != 0){
            return -1;
        }
    }

    if(mark_entries_deleted(fs, span_start_cluster, span_start_offset, span_count) != 0){
        return -1;
    }
    return 0;
}

int fat32_rmdir(fat32_fs_t* fs, const char* name){
    if(!fs || !fs->mounted || !fs->write_sector || !name || name[0] == '\0'){
        return -1;
    }
    if(name[0] == '/'){
        name++;
    }
    if(name[0] == '\0' || strcmp(name, ".") == 0 || strcmp(name, "..") == 0){
        return -1;
    }
    if(fs->cwd_cluster == fs->root_cluster && name[0] == '\0'){
        return -1;
    }

    fat32_dir_entry_t ent;
    uint32_t span_start_cluster = 0, span_start_offset = 0, span_count = 0;

    if(find_entry_in_dir(fs, fs->cwd_cluster, name, &ent, NULL, NULL, &span_start_cluster, &span_start_offset, &span_count) != 0){
        return -1;
    }
    if(!(ent.attr & FAT32_ATTR_DIRECTORY)){
        return -1;
    }
    if(ent.attr & FAT32_ATTR_READ_ONLY){
        return -1;
    }
    if(span_count == 0U){
        return -1;
    }

    uint32_t dir_clus = entry_cluster(&ent);
    if(dir_clus < 2U || dir_clus >= FAT32_EOC_MIN){
        return -1;
    }
    if(dir_clus == fs->cwd_cluster){
        return -1;
    }

    int empty = dir_is_empty(fs, dir_clus);
    if(empty != 1){
        return -1;
    }

    if(fat_free_chain(fs, dir_clus) != 0){
        return -1;
    }
    if(mark_entries_deleted(fs, span_start_cluster, span_start_offset, span_count) != 0){
        return -1;
    }
    return 0;
}

int fat32_read_file(fat32_fs_t* fs, const char* name, char* out_buf, size_t max_len, size_t* out_read){
    if(!fs || !fs->mounted || !name || !out_buf || max_len == 0){
        return -1;
    }
    if(name[0] == '/'){
        name++;
    }

    fat32_dir_entry_t ent;
    if(find_entry_in_dir(fs, fs->cwd_cluster, name, &ent, NULL, NULL, NULL, NULL, NULL) != 0){
        return -1;
    }
    if(ent.attr & FAT32_ATTR_DIRECTORY){
        return -1;
    }

    size_t to_read = ent.file_size;
    if(to_read > max_len - 1){
        to_read = max_len - 1;
    }

    size_t copied = 0;
    uint32_t curr = entry_cluster(&ent);

    while(copied < to_read && curr >= 2U && curr < FAT32_EOC_MIN){
        if(read_cluster(fs, curr, g_cluster_buf) != 0){
            return -1;
        }
        size_t chunk = fs->cluster_size;
        if(chunk > to_read - copied){
            chunk = to_read - copied;
        }
        memcpy(out_buf + copied, g_cluster_buf, chunk);
        copied += chunk;
        curr = fat_get_next(fs, curr);
    }

    out_buf[copied] = '\0';
    if(out_read){
        *out_read = copied;
    }
    return 0;
}

int fat32_write_file(fat32_fs_t* fs, const char* name, const char* data, size_t len){
    if(!fs || !fs->mounted || !fs->write_sector || !name || (!data && len > 0)){
        return -1;
    }
    if(name[0] == '/'){
        name++;
    }
    if(name[0] == '\0' || strcmp(name, ".") == 0 || strcmp(name, "..") == 0){
        return -1;
    }

    fat32_dir_entry_t ent;
    uint32_t slot_clus = 0, slot_off = 0;
    int exists = (find_entry_in_dir(fs, fs->cwd_cluster, name, &ent, &slot_clus, &slot_off, NULL, NULL, NULL) == 0);

    if(exists && (ent.attr & FAT32_ATTR_DIRECTORY)){
        return -1;
    }

    uint32_t old_clus = exists ? entry_cluster(&ent) : 0U;

    uint32_t first_clus = 0U;
    uint32_t prev_clus = 0U;
    size_t offset = 0;

    while(offset < len){
        uint32_t c = fat_alloc_cluster(fs, prev_clus);
        if(c < 2U){
            if(first_clus >= 2U){
                fat_free_chain(fs, first_clus);
            }
            return -1;
        }
        if(first_clus == 0U){
            first_clus = c;
        }
        size_t chunk = fs->cluster_size;
        if(chunk > len - offset){
            chunk = len - offset;
        }
        //why god
        memset(g_cluster_buf, 0, fs->cluster_size);
        memcpy(g_cluster_buf, data + offset, chunk);
        if(write_cluster(fs, c, g_cluster_buf) != 0){
            fat_free_chain(fs, first_clus);
            return -1;
        }
        offset += chunk;
        prev_clus = c;
    }

    if(exists){
        if(old_clus >= 2U){
            fat_free_chain(fs, old_clus);
        }
        entry_set_cluster(&ent, first_clus);
        ent.file_size = (uint32_t)len;
        return write_dir_entry_at(fs, slot_clus, slot_off, &ent);
    }

    if(prepare_dir_entry(fs, fs->cwd_cluster, name, FAT32_ATTR_ARCHIVE, first_clus, (uint32_t)len, NULL, NULL) != 0){
        if(first_clus >= 2U){
            fat_free_chain(fs, first_clus);
        }
        return -1;
    }
    return 0;
}

int fat32_ls(fat32_fs_t* fs){
    if(!fs || !fs->mounted){
        return -1;
    }
    uint32_t entries_per_cluster = fs->cluster_size / sizeof(fat32_dir_entry_t);
    uint32_t curr = fs->cwd_cluster;

    char lfn_chars[FAT32_MAX_LFN_LEN + 1];
    uint8_t lfn_expected_csum = 0;
    int lfn_valid = 0;
    int lfn_next_seq = 0;

    while(curr >= 2U && curr < FAT32_EOC_MIN){
        if(read_cluster(fs, curr, g_cluster_buf) != 0){
            return -1;
        }
        //i think its impressive what my boredom leads me to do.
        fat32_dir_entry_t* entries = (fat32_dir_entry_t*)g_cluster_buf;
        for(uint32_t idx = 0; idx < entries_per_cluster; idx++){
            uint8_t first = (uint8_t)entries[idx].name[0];
            if(first == 0x00U){
                return 0;
            }
            if(first == 0xE5U){
                lfn_valid = 0;
                continue;
            }
            //i spent some time debugging this
            if(entries[idx].attr == FAT32_ATTR_LFN){
                const fat32_lfn_entry_t* lfn = (const fat32_lfn_entry_t*)&entries[idx];
                int is_last = (lfn->order & 0x40U) != 0;
                int seq = (int)(lfn->order & 0x3FU);
                if(seq < 1 || seq > 20){
                    lfn_valid = 0;
                    continue;
                }
                if(is_last){
                    memset(lfn_chars, 0, sizeof(lfn_chars));
                    lfn_expected_csum = lfn->checksum;
                    lfn_valid = 1;
                    lfn_next_seq = seq;
                } else if(!lfn_valid || seq != lfn_next_seq || lfn->checksum != lfn_expected_csum){
                    lfn_valid = 0;
                    continue;
                }

                uint16_t slice[13];
                lfn_extract_slice(lfn, slice);
                size_t base_idx = (size_t)(seq - 1) * 13U;
                for(int k = 0; k < 13 && base_idx + (size_t)k < FAT32_MAX_LFN_LEN; k++){
                    uint16_t wc = slice[k];
                    if(wc == 0x0000U || wc == 0xFFFFU){
                        break;
                    }
                    lfn_chars[base_idx + (size_t)k] = (wc < 0x80U) ? (char)wc : '?';
                }
                lfn_next_seq--;
                continue;
            }
            if(entries[idx].attr & FAT32_ATTR_VOLUME_ID){
                lfn_valid = 0;
                continue;
            }

            char disp[FAT32_MAX_LFN_LEN + 1];
            if(lfn_valid && lfn_next_seq == 0 && lfn_checksum(&entries[idx]) == lfn_expected_csum && lfn_chars[0] != '\0'){
                strcpy(disp, lfn_chars);
            } else {
                sfn_to_display(&entries[idx], disp, sizeof(disp));
            }

            if(entries[idx].attr & FAT32_ATTR_DIRECTORY){
                printf("<DIR>  %s\n", disp);
            } else {
                printf("       %s  (%u bytes)\n", disp, entries[idx].file_size);
            }

            lfn_valid = 0;
        }
        curr = fat_get_next(fs, curr);
    }
    return 0;
}

const char* fat32_pwd(fat32_fs_t* fs){
    if(!fs || !fs->mounted){
        return "/";
    }
    return fs->cwd_path;
}

const char* fat32_current_path(void){
    return fat32_pwd(g_fs);
}

void fat32_shell_init(fat32_fs_t* fs){
    g_fs = fs;
}

static const char* skip_spaces(const char* s){
    while(*s == ' '){
        s++;
    }
    return s;
}

void cmd_read(const char* args){
    if(!g_fs || !g_fs->mounted){
        printf("FAT32 not mounted.\n");
        return;
    }
    const char* name = skip_spaces(args ? args : "");
    if(*name == '\0'){
        printf("Usage: read <filename>\n");
        return;
    }
    char buf[1024];
    size_t read_bytes = 0;
    if(fat32_read_file(g_fs, name, buf, sizeof(buf), &read_bytes) != 0){
        printf("Failed to read file: %s\n", name);
        return;
    }
    printf("%s\n", buf);
}

void cmd_write(const char* args){
    if(!g_fs || !g_fs->mounted){
        printf("FAT32 not mounted.\n");
        return;
    }
    const char* p = skip_spaces(args ? args : "");
    if(*p == '\0'){
        printf("Usage: write <filename> <text>\n");
        return;
    }
    char fname[128];
    size_t fi = 0;
    while(*p && *p != ' '){
        if(fi >= sizeof(fname) - 1){
            printf("Filename too long.\n");
            return;
        }
        fname[fi++] = *p++;
    }
    fname[fi] = '\0';
    while(*p == ' '){
        p++;
    }
    if(fat32_write_file(g_fs, fname, p, strlen(p)) != 0){
        printf("Failed to write file: %s\n", fname);
        return;
    }
    printf("Wrote %s\n", fname);
}

void cmd_cd(const char* args){
    if(!g_fs || !g_fs->mounted){
        printf("FAT32 not mounted.\n");
        return;
    }
    const char* target = skip_spaces(args ? args : "");
    if(*target == '\0'){
        target = "/";
    }
    if(fat32_cd(g_fs, target) != 0){
        printf("Directory not found: %s\n", target);
    }
}

void cmd_mkdir(const char* args){
    if(!g_fs || !g_fs->mounted){
        printf("FAT32 not mounted.\n");
        return;
    }
    const char* name = skip_spaces(args ? args : "");
    if(*name == '\0'){
        printf("Usage: mkdir <dirname>\n");
        return;
    }
    if(fat32_mkdir(g_fs, name) != 0){
        printf("Failed to create directory: %s\n", name);
        return;
    }
    printf("Created directory: %s\n", name);
}

void cmd_rm(const char* args){
    if(!g_fs || !g_fs->mounted){
        printf("FAT32 not mounted.\n");
        return;
    }
    const char* name = skip_spaces(args ? args : "");
    if(*name == '\0'){
        printf("Usage: rm <filename>\n");
        return;
    }
    if(fat32_rm(g_fs, name) != 0){
        printf("Failed to remove file: %s\n", name);
        return;
    }
    printf("Removed %s\n", name);
}

void cmd_rmdir(const char* args){
    if(!g_fs || !g_fs->mounted){
        printf("FAT32 not mounted.\n");
        return;
    }
    const char* name = skip_spaces(args ? args : "");
    if(*name == '\0'){
        printf("Usage: rmdir <dirname>\n");
        return;
    }
    if(fat32_rmdir(g_fs, name) != 0){
        printf("Failed to remove directory: '%s'. Is there anything in the directory? Or does it even exist?\n", name);
        return;
    }
    printf("Removed directory: %s\n", name);
}

void cmd_ls(void){
    if(!g_fs || !g_fs->mounted){
        printf("FAT32 not mounted.\n");
        return;
    }
    fat32_ls(g_fs);
}

void cmd_pwd(void){
    if(!g_fs || !g_fs->mounted){
        printf("FAT32 not mounted.\n");
        return;
    }
    printf("%s\n", fat32_pwd(g_fs));
}