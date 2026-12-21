#include <stdint.h>
#include "fat32.h"
//File made on Nov. 25. 2026
#define ATA_DATA       0x1F0 //this is a 16 bit data register
#define ATA_SEC_CNT    0x1F2 //this is a sector count
#define ATA_LBA_LO     0x1F3 //lba bits 0 - 7
#define ATA_LBA_MID    0x1F4 //lba bits 8 - 15
#define ATA_LBA_HI     0x1F5 //lba bits 16 - 23
#define ATA_DRIVE_HEAD 0x1F6 //drive select and lba bits 24 - 27
#define ATA_CMD_STATUS 0x1F7 //cmd write / status read

#define ATA_CMD_READ_PIO    0x20
#define ATA_CMD_WRITE_PIO   0x30
#define ATA_CMD_CACHE_FLUSH 0xE7

#define ATA_SR_ERR 0x01 //this means error
#define ATA_SR_DRQ 0x08 //this means data request is ready
#define ATA_SR_BSY 0x80 //this means it is busy
//It is Nov 26. and i realize having more than 128 gigabytes of max storage is better.
//Lets set it to 128 PebiBytes!! whichh is around  131.072 TiB which is around 134.217.728 GiB
#define ATA_CMD_READ_PIO_EXT    0x24   //read sectors ext  (48-bit)
#define ATA_CMD_WRITE_PIO_EXT   0x34   //write sectors ext  (48-bit)
#define ATA_CMD_IDENTIFY       0xEC

extern uint8_t inb(uint16_t port);
extern void outb(uint16_t port, uint8_t val);
extern uint16_t inw(uint16_t port);
extern void outw(uint16_t port, uint16_t val);

static int g_lba48_supported=0;   //set by ata_probe()

//wait 400 nanoseconds to give some time to update
//doesnt do shit on emulation (i think) but its essential on actual hardware
static void ata_io_wait_400ns(void) {
    for(int i=0;i<4;i++){
        inb(ATA_CMD_STATUS);
    }
}
//wait until its not busy
static int ata_wait_ready(void) {
    for(int i=0;i<100000;i++){
        uint8_t st=inb(ATA_CMD_STATUS);
        if(st==0xFF){
            return -1;
        }
        if(!(st & ATA_SR_BSY)){
            return (st & ATA_SR_ERR) ? -1 : 0;
        }
    }
    return -1;
}
//wait until data is ready
static int ata_wait_drq(void) {
    for(int i=0;i<100000;i++){
        uint8_t st=inb(ATA_CMD_STATUS);
        if(st==0xFF){
            return -1;
        }
        if(st & ATA_SR_ERR){
            return -1;
        }
        if(!(st & ATA_SR_BSY) && (st & ATA_SR_DRQ)){
            return 0;
        }
    }
    return -1;
}

int ata_probe(void) {
    if(ata_wait_ready()!=0) return -1;

    outb(ATA_DRIVE_HEAD, 0xA0);     //master chs select for identify
    outb(ATA_SEC_CNT, 0);
    outb(ATA_LBA_LO, 0);
    outb(ATA_LBA_MID, 0);
    outb(ATA_LBA_HI, 0);
    outb(ATA_CMD_STATUS, ATA_CMD_IDENTIFY);
    ata_io_wait_400ns();

    uint8_t st=inb(ATA_CMD_STATUS);
    if(st==0xFF){
        return -1; //incase of no device 
    }
    if(ata_wait_drq()!=0){
        return -1;
    }
    uint16_t id[256];
    for(int i=0;i<256;i++) id[i]=inw(ATA_DATA);
    //"hey do u actually support this?"
    if((id[83] & (1u << 10))!=0){
        g_lba48_supported=1;
    }
    else{
        g_lba48_supported=0;
    }
    return 0;
}

int ata_read_sector64(uint64_t lba, uint8_t* buf) {
    if(!buf){
        return -1;
    }
    if(!g_lba48_supported && (lba >> 28)){ //if you cant reach it
        return -1;
    }

    if(ata_wait_ready()!=0){
        return -1;
    }
    if(g_lba48_supported) {
        //high pass
        outb(ATA_DRIVE_HEAD, 0x40);                         //lba mode
        outb(ATA_SEC_CNT,   (uint8_t)(1 >> 8));             //count hi = 0
        outb(ATA_LBA_LO,    (uint8_t)(lba >> 24));
        outb(ATA_LBA_MID,   (uint8_t)(lba >> 32));
        outb(ATA_LBA_HI,    (uint8_t)(lba >> 40));
        ata_io_wait_400ns();

        //low pass
        outb(ATA_SEC_CNT,   1);                             //count lo = 1
        outb(ATA_LBA_LO,    (uint8_t)(lba));
        outb(ATA_LBA_MID,   (uint8_t)(lba >> 8));
        outb(ATA_LBA_HI,    (uint8_t)(lba >> 16));
        outb(ATA_DRIVE_HEAD, (uint8_t)(0x40 | ((lba >> 24) & 0x0F)));
        outb(ATA_CMD_STATUS, ATA_CMD_READ_PIO_EXT);         //0x24
    } else {
        outb(ATA_DRIVE_HEAD, (uint8_t)(0xE0 | ((lba >> 24) & 0x0F)));
        outb(ATA_SEC_CNT,   1);
        outb(ATA_LBA_LO,    (uint8_t)(lba));
        outb(ATA_LBA_MID,   (uint8_t)(lba >> 8));
        outb(ATA_LBA_HI,    (uint8_t)(lba >> 16));
        outb(ATA_CMD_STATUS, ATA_CMD_READ_PIO);             //0x20
    }

    ata_io_wait_400ns();
    if(ata_wait_drq()!=0){
        return -1;
    }
    uint16_t* wbuf=(uint16_t*)buf;
    for(int i=0;i<256;i++) wbuf[i]=inw(ATA_DATA);
    return 0;
}

int ata_write_sector64(uint64_t lba, const uint8_t* buf) {
    if(!buf){
        return -1;
    }
    if(!g_lba48_supported && (lba >> 28)){
        return -1;
    }
    if(ata_wait_ready()!=0){
        return -1;
    }
    if(g_lba48_supported) {
        outb(ATA_DRIVE_HEAD, 0x40);
        outb(ATA_SEC_CNT,   (uint8_t)(1 >> 8));
        outb(ATA_LBA_LO,    (uint8_t)(lba >> 24));
        outb(ATA_LBA_MID,   (uint8_t)(lba >> 32));
        outb(ATA_LBA_HI,    (uint8_t)(lba >> 40));
        ata_io_wait_400ns();

        outb(ATA_SEC_CNT,   1);
        outb(ATA_LBA_LO,    (uint8_t)(lba));
        outb(ATA_LBA_MID,   (uint8_t)(lba >> 8));
        outb(ATA_LBA_HI,    (uint8_t)(lba >> 16));
        outb(ATA_DRIVE_HEAD, (uint8_t)(0x40 | ((lba >> 24) & 0x0F)));
        outb(ATA_CMD_STATUS, ATA_CMD_WRITE_PIO_EXT);        //0x34
    } else {
        outb(ATA_DRIVE_HEAD, (uint8_t)(0xE0 | ((lba >> 24) & 0x0F)));
        outb(ATA_SEC_CNT,   1);
        outb(ATA_LBA_LO,    (uint8_t)(lba));
        outb(ATA_LBA_MID,   (uint8_t)(lba >> 8));
        outb(ATA_LBA_HI,    (uint8_t)(lba >> 16));
        outb(ATA_CMD_STATUS, ATA_CMD_WRITE_PIO);            //0x30
    }

    ata_io_wait_400ns();
    if(ata_wait_drq()!=0){
        return -1;
    }
    const uint16_t* wbuf=(const uint16_t*)buf;
    for(int i=0;i<256;i++) outw(ATA_DATA, wbuf[i]);

    outb(ATA_CMD_STATUS, ATA_CMD_CACHE_FLUSH);
    if(ata_wait_ready()!=0){
        return -1;
    }
    return 0;
}

//some wrappers, Yum!
int ata_read_sector(uint64_t lba, uint8_t* buf) {
    return ata_read_sector64(lba, buf);
}
int ata_write_sector(uint64_t lba, const uint8_t* buf) {
    return ata_write_sector64(lba, buf);
}