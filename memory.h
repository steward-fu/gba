// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef __MEMORY_H__
#define __MEMORY_H__

#define convert_palette(value) value = ((value & 0x1f) << 11) | ((value & 0x03e0) << 1) | (value >> 10)

typedef enum { DMA_START_IMMEDIATELY, DMA_START_VBLANK, DMA_START_HBLANK, DMA_START_SPECIAL, DMA_INACTIVE } dma_start_type;

typedef enum { DMA_16BIT, DMA_32BIT } dma_length_type;

typedef enum { DMA_NO_REPEAT, DMA_REPEAT } dma_repeat_type;

typedef enum { DMA_INCREMENT, DMA_DECREMENT, DMA_FIXED, DMA_RELOAD } dma_increment_type;

typedef enum { DMA_NO_IRQ, DMA_TRIGGER_IRQ } dma_irq_type;

typedef enum { DMA_DIRECT_SOUND_A, DMA_DIRECT_SOUND_B, DMA_NO_DIRECT_SOUND } dma_ds_type;

typedef struct {
    uint32_t dma_channel;
    uint32_t source_address;
    uint32_t dest_address;
    uint32_t length;
    dma_repeat_type repeat_type;
    dma_ds_type direct_sound_channel;
    dma_increment_type source_direction;
    dma_increment_type dest_direction;
    dma_length_type length_type;
    dma_start_type start_type;
    dma_irq_type irq;
} dma_transfer_type;

typedef enum {
    REG_DISPCNT = 0x000,
    REG_DISPSTAT = 0x002,
    REG_VCOUNT = 0x003,
    REG_BG0CNT = 0x004,
    REG_BG1CNT = 0x005,
    REG_BG2CNT = 0x006,
    REG_BG3CNT = 0x007,
    REG_BG0HOFS = 0x08,
    REG_BG0VOFS = 0x09,
    REG_BG1HOFS = 0x0A,
    REG_BG1VOFS = 0x0B,
    REG_BG2HOFS = 0x0C,
    REG_BG2VOFS = 0x0D,
    REG_BG3HOFS = 0x0E,
    REG_BG3VOFS = 0x0F,
    REG_BG2PA = 0x10,
    REG_BG2PB = 0x11,
    REG_BG2PC = 0x12,
    REG_BG2PD = 0x13,
    REG_BG2X_L = 0x14,
    REG_BG2X_H = 0x15,
    REG_BG2Y_L = 0x16,
    REG_BG2Y_H = 0x17,
    REG_BG3PA = 0x18,
    REG_BG3PB = 0x19,
    REG_BG3PC = 0x1A,
    REG_BG3PD = 0x1B,
    REG_BG3X_L = 0x1C,
    REG_BG3X_H = 0x1D,
    REG_BG3Y_L = 0x1E,
    REG_BG3Y_H = 0x1F,
    REG_WIN0H = 0x20,
    REG_WIN1H = 0x21,
    REG_WIN0V = 0x22,
    REG_WIN1V = 0x23,
    REG_WININ = 0x24,
    REG_WINOUT = 0x25,
    REG_BLDCNT = 0x28,
    REG_BLDALPHA = 0x29,
    REG_BLDY = 0x2A,
    REG_TM0D = 0x80,
    REG_TM0CNT = 0x81,
    REG_TM1D = 0x82,
    REG_TM1CNT = 0x83,
    REG_TM2D = 0x84,
    REG_TM2CNT = 0x85,
    REG_TM3D = 0x86,
    REG_TM3CNT = 0x87,
    REG_P1 = 0x098,
    REG_P1CNT = 0x099,
    REG_RCNT = 0x9A,
    REG_IE = 0x100,
    REG_IF = 0x101,
    REG_IME = 0x104,
    REG_HALTCNT = 0x180
} hardware_register;

typedef enum {
    FLASH_DEVICE_MACRONIX_64KB = 0x1C,
    FLASH_DEVICE_AMTEL_64KB = 0x3D,
    FLASH_DEVICE_SST_64K = 0xD4,
    FLASH_DEVICE_PANASONIC_64KB = 0x1B,
    FLASH_DEVICE_MACRONIX_128KB = 0x09
} flash_device_id_type;

typedef enum { FLASH_MANUFACTURER_MACRONIX = 0xC2, FLASH_MANUFACTURER_AMTEL = 0x1F, FLASH_MANUFACTURER_PANASONIC = 0x32, FLASH_MANUFACTURER_SST = 0xBF } flash_manufacturer_id_type;

typedef enum { BACKUP_SRAM, BACKUP_FLASH, BACKUP_EEPROM, BACKUP_NONE } backup_type_type;

typedef enum { SRAM_SIZE_32KB, SRAM_SIZE_64KB } sram_size_type;

typedef enum { FLASH_BASE_MODE, FLASH_ERASE_MODE, FLASH_ID_MODE, FLASH_WRITE_MODE, FLASH_BANKSWITCH_MODE } flash_mode_type;

typedef enum { FLASH_SIZE_64KB, FLASH_SIZE_128KB } flash_size_type;

typedef enum { EEPROM_512_BYTE, EEPROM_8_KBYTE } eeprom_size_type;

typedef enum {
    EEPROM_BASE_MODE,
    EEPROM_READ_MODE,
    EEPROM_READ_HEADER_MODE,
    EEPROM_ADDRESS_MODE,
    EEPROM_WRITE_MODE,
    EEPROM_WRITE_ADDRESS_MODE,
    EEPROM_ADDRESS_FOOTER_MODE,
    EEPROM_WRITE_FOOTER_MODE
} eeprom_mode_type;

typedef enum { RTC_DISABLED, RTC_IDLE, RTC_COMMAND, RTC_OUTPUT_DATA, RTC_INPUT_DATA } rtc_state_type;

typedef enum { RTC_WRITE_TIME, RTC_WRITE_TIME_FULL, RTC_WRITE_STATUS } rtc_write_mode_type;

typedef struct {
    struct {
        int x[2];
        int y[2];
    } affine;

    dma_transfer_type dma[4];

    backup_type_type backup_type;
    sram_size_type sram_size;

    flash_mode_type flash_mode;
    uint32_t flash_command_position;
    uint8_t *flash_bank_ptr;
    flash_device_id_type flash_device_id;
    flash_manufacturer_id_type flash_manufacturer_id;
    flash_size_type flash_size;

    eeprom_size_type eeprom_size;
    eeprom_mode_type eeprom_mode;
    uint32_t eeprom_address_length;
    uint32_t eeprom_address;
    int32_t eeprom_counter;
    uint8_t eeprom_buffer[8];

    rtc_state_type rtc_state;
    rtc_write_mode_type rtc_write_mode;
    uint8_t rtc_registers[3];
    uint32_t rtc_command;
    uint32_t rtc_data[12];
    uint32_t rtc_status;
    uint32_t rtc_data_bytes;
    int32_t rtc_bit_count;
} mymem_t;

uint8_t read_memory8(uint32_t address);
uint32_t read_memory16(uint32_t address);
uint16_t read_memory16_signed(uint32_t address);
uint32_t read_memory32(uint32_t address);
cpu_alert_type write_memory8(uint32_t address, uint8_t value);
cpu_alert_type write_memory16(uint32_t address, uint16_t value);
cpu_alert_type write_memory32(uint32_t address, uint32_t value);

extern uint8_t *memory_regions[16];
extern uint32_t memory_limits[16];

/* EDIT: Shouldn't this be extern ?! */
extern uint32_t waitstate_cycles_sequential[16][3];

extern uint32_t gamepak_size;
extern char gamepak_title[13];
extern char gamepak_code[5];
extern char gamepak_maker[3];
extern char gamepak_filename[512];

cpu_alert_type dma_transfer(dma_transfer_type *dma);
uint8_t *memory_region(uint32_t address, uint32_t *memory_limit);
uint32_t load_gamepak(char *name);
uint32_t load_backup(char *name);
int32_t load_bios(char *name);
void update_backup();
void update_backup_force();
void init_memory();
void init_gamepak_buffer();
void bios_region_read_allow();
void bios_region_read_protect();
uint8_t *load_gamepak_page(uint32_t physical_index);
void memory_write_mem_savestate(FILE *savestate_file);
void memory_read_savestate(FILE *savestate_file);
void load_state(char *savestate_filename);
void save_state(char *savestate_filename, uint16_t *screen_capture);

extern uint8_t *gamepak_rom;
extern uint32_t gamepak_ram_buffer_size;
extern uint32_t oam_update;
extern uint32_t gbc_sound_update;
extern uint32_t gbc_sound_wave_update;

extern uint8_t *write_mem_ptr;

extern uint16_t palette_ram[512];
extern uint16_t oam_ram[512];
extern uint16_t palette_ram_converted[512];
extern uint16_t io_registers[1024 * 16];
extern uint8_t ewram[1024 * 256 * 2];
extern uint8_t iwram[1024 * 32 * 2];
extern uint8_t vram[1024 * 96 * 2];

extern uint8_t bios_rom[1024 * 32];
extern uint32_t bios_read_protect;

extern uint8_t *memory_map_read[8 * 1024];
extern uint32_t *reg;
extern uint8_t *memory_map_write[8 * 1024];


int quit_dma(void);
int init_dma(void);

#endif
