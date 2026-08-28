#include <stdio.h>
#include <cstring>
#include "pico/stdlib.h"
#include "pico/multicore.h"
#include "hardware/divider.h"
#include "hardware/clocks.h"
#include "hardware/vreg.h"
#include "hardware/watchdog.h"
#include "ff.h"
#include "tusb.h"
#include "gamepad.h"
#include "menu.h"
#include "nespad.h"
#include "wiipad.h"
#include "FrensHelpers.h"
#include "settings.h"
#include "FrensFonts.h"
#include "vumeter.h"
#include "menu_settings.h"

int nes_main(); // Forward declaration of nes_main  function
int gb_main();  // Forward declaration of gb_main  function
int sms_main(); // Forward declaration of sms_main function
int md_main();  // Forward declaration of md_main  function
#define EMULATOR_CLOCKFREQ_KHZ 252000
#define AUDIOBUFFERSIZE (1024 * 4)   // * 4 for Genesis

bool isFatalError = false;
char *romName;
static uint32_t CPUFreqKHz = EMULATOR_CLOCKFREQ_KHZ;

// Visibility configuration for options menu
// 1 = show option line, 0 = hide.
// Order must match enum in menu_settings.h
const int8_t g_settings_visibility_main[MOPT_COUNT] = {
       0,                               // Exit Game, or back to menu. Always visible when in-game.
    0,                               // Reset Game
    BOOTLOADER_BUILD,                // Return to emuLoader picker (only when built for the loader)
    0,                               // Save / Restore State
    1,                               // Screen Mode
    0,                               // Scanlines toggle (superseded by Screen Mode)
    HSTX,                            // Scanline Type (HSTX only)
    1,                               // FPS Overlay
    0,                               // Audio Enable
    0,                               // Frame Skip
    HSTX && ENABLEDVI,                            // Display Mode (HDMI or DVI, only when HSTX is enabled, because non-HSTX builds always use HDMI)
    (EXT_AUDIO_IS_ENABLED ), // External Audio
    1,                               // Font Color
    1,                               // Font Back Color
    ENABLE_VU_METER,                 // VU Meter
    //(HW_CONFIG == 8),                // Fruit Jam Internal Speaker
    (HW_CONFIG == 8),                // Fruit Jam Volume Control
    0,                               // DMG Palette (NES emulator does not use GameBoy palettes)
    0,                               // Border Mode (Super Gameboy style borders not applicable for NES)
    1,                               // Rapid Fire on A
    1,                               // Rapid Fire on B
    0,                               // Auto Insert Disk A, enabled at runtime on RP2350
    0,                               // Auto Swap FDS, enabled at runtime on RP2350
    0,                               // FDS Disk Swap (toggled on after fdsParse succeeds)
    0,                               // Overclock (CPU high clock toggle)
    1,                               // Enter bootsel mode
};

// dummy placeholder for pce ad o2e to avoid link errors because PCE/O2E emulator is not implemented
const int8_t g_settings_visibility_pce[MOPT_COUNT]{};
const int8_t g_settings_visibility_o2e[MOPT_COUNT]{};

const uint8_t g_available_screen_modes_main[] = {
    0, // SCANLINE_8_7,
    0, // NOSCANLINE_8_7,
    0, // SCANLINE_1_1,
    1  // NOSCANLINE_1_1
};

// Placeholder splash screen for the menu system
void splash()
{
    char s[SCREEN_COLS + 1];
    int fgcolor = DEFAULT_FGCOLOR;
    int bgcolor = DEFAULT_BGCOLOR;
    ClearScreen(bgcolor);

    strcpy(s, "retroJam");
    putText(SCREEN_COLS / 2 - strlen(s) / 2, 2, s, fgcolor, bgcolor);

    strcpy(s, "a multi retro game Emulator");
    putText(SCREEN_COLS / 2 - strlen(s) / 2, 4, s, fgcolor, bgcolor);
    
    strcpy(s, "for the Adafruit Fruit Jam");
    putText(SCREEN_COLS / 2 - strlen(s) / 2, 6, s, fgcolor, bgcolor);

    strcpy(s, "A project created by");
    putText(SCREEN_COLS / 2 - strlen(s) / 2, 9, s, fgcolor, bgcolor);
    strcpy(s, "@frenskefrens");
    putText(SCREEN_COLS / 2 - strlen(s) / 2, 11, s, CLIGHTBLUE, bgcolor);

    strcpy(s, "Supported systems:");
    putText(SCREEN_COLS / 2 - strlen(s) / 2, 14, s, fgcolor, bgcolor);
    
    strcpy(s, "Nintendo Entertainment System");
    putText(SCREEN_COLS / 2 - strlen(s) / 2, 16, s, CGREEN, bgcolor);
    
    strcpy(s, "Nintendo Game Boy");
    putText(SCREEN_COLS / 2 - strlen(s) / 2, 17, s, CGREEN, bgcolor);

    strcpy(s, "Nintendo Game Boy Color");
    putText(SCREEN_COLS / 2 - strlen(s) / 2, 18, s, CGREEN, bgcolor);

    strcpy(s, "Sega Master System/Game Gear");
    putText(SCREEN_COLS / 2 - strlen(s) / 2, 19, s, CGREEN, bgcolor);

    strcpy(s, "Sega Genesis/Mega Drive");
    putText(SCREEN_COLS / 2 - strlen(s) / 2, 20, s, CGREEN, bgcolor);


    // strcpy(s, "(Emulators not yet implemented)");
    // putText(SCREEN_COLS / 2 - strlen(s) / 2, 17, s, CRED, bgcolor);

    strcpy(s, "https://github.com/");
    putText(SCREEN_COLS / 2 - strlen(s) / 2, 25, s, CLIGHTBLUE, bgcolor);
    strcpy(s, "PicoPlus-devel/retroJam");
    putText(SCREEN_COLS / 2 - strlen(s) / 2, 26, s, CLIGHTBLUE, bgcolor);
}

int main()
{
    vreg_voltage voltage = VREG_VOLTAGE_1_20;
    bool freqOverruled = false;
    char selectedRom[FF_MAX_LFN];
    romName = selectedRom;
    ErrorMessage[0] = selectedRom[0] = 0;
    Frens::FlashParams *flashParams;
    // assign flashParams to point to flash location
    flashParams = (Frens::FlashParams *)FLASHPARAM_ADDRESS;
    if ( Frens::validateFlashParams(*flashParams) ) {
        CPUFreqKHz = flashParams->cpuFreqKHz;
        voltage = flashParams->voltage;
        freqOverruled = true;
    }
    Frens::setClocksAndStartStdio(CPUFreqKHz, voltage);
    printf("Checking flash params at 0x%08X\n", (uintptr_t)flashParams);
    printf("==========================================================================================\n");
    printf("retroJam %s\n", SWVERSION);
    printf("Build date: %s\n", __DATE__);
    printf("Build time: %s\n", __TIME__);
    printf("CPU freq: %d kHz\n", clock_get_hz(clk_sys) / 1000);
#if HSTX
    printf("HSTX freq: %d\n", clock_get_hz(clk_hstx) / 1000);
#endif
    printf("Stack size: %d bytes\n", PICO_STACK_SIZE);
    printf("==========================================================================================\n");
    printf("Starting up...\n");
    if (freqOverruled)
    {
        printf("CPU Frequency overruled by flash param to %d kHz\n", CPUFreqKHz);
    }

    // Initialize settings with a generic emulator type
    // When specific emulators are added, this should be changed appropriately
    FrensSettings::initSettings(FrensSettings::emulators::MULTI);
    
    // Initialize display and SD card
    // Note: Audio buffer size can be adjusted based on emulator requirements
    isFatalError = !Frens::initAll(selectedRom, CPUFreqKHz, 4, 4, AUDIOBUFFERSIZE, false, true);
  
    bool showSplash = true;
    if (!isFatalError)
    {
        if (!Frens::isPsramEnabled())
        {
            snprintf(ErrorMessage, 256, "PSRAM is not detected!");
            isFatalError = true;
        }
        else
        {
            ErrorMessage[0] = 0;
            isFatalError = false;
        }
    }
    while (true)
    {

        g_settings_visibility = g_settings_visibility_main;
        g_available_screen_modes = g_available_screen_modes_main;
        // Show menu with supported file extensions
        // .nes = NES ROMs
        // .md .bin .gen = Sega Genesis/MegaDrive ROMs
        // .sms = Master System ROMs
        // .gg = Game Gear ROMs
        // .gb = GameBoy ROMs
        // .gbc = GameBoy Color ROMs
        menu("retroJam", ErrorMessage, isFatalError, showSplash, ".nes .fds .nsf .md .gen .bin .sms .gg .gb .gbc", selectedRom);
        printf("Selected ROM from menu: %s\n", selectedRom);
        printf("ROM selected: %s\n", selectedRom);
        printf("Launching  %s emulator\n", FrensSettings::getEmulatorTypeString());
        if ( FrensSettings::getEmulatorType() == FrensSettings::emulators::NES ) {
            printf("Launching NES emulator...\n");
            // Launch NES emulator
            nes_main(); 
        } else if ( FrensSettings::getEmulatorType() == FrensSettings::emulators::GENESIS ) {
            printf("Launching Genesis/MegaDrive emulator...\n");
            // Launch Genesis/MegaDrive emulator
            md_main();
        } else if ( FrensSettings::getEmulatorType() == FrensSettings::emulators::GAMEBOY ) {
            printf("Launching GameBoy/GameBoy Color emulator...\n");
            // Launch GameBoy/GameBoy Color emulator
            gb_main(); 
        } else if ( FrensSettings::getEmulatorType() == FrensSettings::emulators::SMS ) {
            printf("Launching Sega Master System/Game Gear emulator...\n");
            // Launch Sega Master System/Game Gear emulator
            sms_main();
        }
        
        else {
            printf("Unsupported ROM format selected.\n");
        }
        
        // Clear the selection to return to menu
        selectedRom[0] = 0;
        showSplash = false;
    }

    return 0;
}
