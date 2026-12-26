// sdk: 10.6
// The Power Manager (Power.h). Expected results come from the Carbon Power Manager
// Reference: "many of these functions do nothing on Mac OS X"; BatteryStatus,
// DelaySystemIdle, DisableWUTime, GetLastActivity, GetSoundMixerState, GetStartupTimer,
// GetWUTime, HardDiskQInstall, HardDiskQRemove, ModemStatus, PMgrStateQInstall,
// PMgrStateQRemove, SetSoundMixerState, SetStartupTimer and SetWUTime "will return an
// unimpErr error"; IdleUpdate "returns the value in the Ticks global variable" (Inside
// Macintosh: Devices, chapter 6). The values the do-nothing getters return are
// decisions recorded in docs/specs/carbon-core.md, Phase 5.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <CoreServices/CoreServices.h>
#include <stdio.h>
#include <string.h>

static int calls;

static void hd_proc(HDQueueElement *e)
{
    (void)e;
    ++calls;
}

static void state_proc(PMgrQueueElement *e, long bits)
{
    (void)e;
    (void)bits;
    ++calls;
}

int main(void)
{
    Byte status = 0x55, power = 0x55;
    printf("battery status %d\n", BatteryStatus(&status, &power));
    printf("modem status %d\n", ModemStatus(&status));
    printf("delay idle %d disable wakeup %d\n", DelaySystemIdle(), DisableWUTime());
    long wake = 0;
    Byte flag = 0;
    printf("wakeup %d set %d\n", GetWUTime(&wake, &flag), SetWUTime(0));
    ActivityInfo activity;
    printf("last activity %d\n", GetLastActivity(&activity));
    SoundMixerByte mixer = 0;
    printf("mixer %d %d\n", GetSoundMixerState(&mixer), SetSoundMixerState(&mixer));
    StartupTime startup;
    memset(&startup, 0, sizeof(startup));
    printf("startup timer %d %d\n", GetStartupTimer(&startup), SetStartupTimer(&startup));
    HDQueueElement hd;
    memset(&hd, 0, sizeof(hd));
    hd.hdQType = HDPwrQType;
    hd.hdProc = (NewHDSpindownUPP)(hd_proc);
    printf("hard disk queue %d %d\n", HardDiskQInstall(&hd), HardDiskQRemove(&hd));
    PMgrQueueElement pm;
    memset(&pm, 0, sizeof(pm));
    pm.pmQType = PMgrStateQType;
    pm.pmProc = (NewPMgrStateChangeUPP)(state_proc);
    printf("state queue %d %d\n", PMgrStateQInstall(&pm), PMgrStateQRemove(&pm));
    (InvokeHDSpindownUPP)(&hd, hd.hdProc);
    (InvokePMgrStateChangeUPP)(&pm, 0, pm.pmProc);
    (DisposeHDSpindownUPP)(hd.hdProc);
    (DisposePMgrStateChangeUPP)(pm.pmProc);
    printf("upps called %d\n", calls);

    AOn();
    AOnIgnoreModem();
    BOn();
    AOff();
    BOff();
    AutoSleepControl(false);
    DimmingControl(false);
    DisableIdle();
    EnableIdle();
    EnableProcessorCycling(true);
    SetDimSuspendState(true);
    SetDimmingTimeout(4);
    SetHardDiskTimeout(4);
    SetSleepTimeout(4);
    SetIntModemState(0);
    SetSCSIDiskModeAddress(3);
    SetSpindownDisable(true);
    SpinDownHardDisk();
    WakeupTime wt;
    memset(&wt, 0x55, sizeof(wt));
    SetWakeupTimer(&wt);
    printf("setters return\n");

    printf("timeouts %d %d %d\n", GetSleepTimeout(), GetHardDiskTimeout(), GetDimmingTimeout());
    printf("controls %d %d %d %d\n", IsAutoSlpControlDisabled(), IsDimmingControlDisabled(), IsSpindownDisabled(),
           GetDimSuspendState());
    printf("processor full %d cycling %d set speed %d\n", FullProcessorSpeed(), IsProcessorCyclingEnabled(),
           SetProcessorSpeed(false));
    printf("disk powered %d scsi %d modem 0x%x\n", HardDiskPowered(), GetSCSIDiskModeAddress(),
           (unsigned)GetIntModemInfo());
    printf("features 0x%x selectors %d\n", (unsigned)PMFeatures(), PMSelectorCount());
    BatteryInfo info;
    memset(&info, 0x55, sizeof(info));
    GetScaledBatteryInfo(0, &info);
    printf("battery info %d %d %d %d\n", info.flags, info.warningLevel, info.reserved, info.batteryLevel);
    BatteryTimeRec times;
    memset(&times, 0x55, sizeof(times));
    GetBatteryTimes(0, &times);
    printf("battery times %lu %lu %lu %lu\n", times.expectedBatteryTime, times.minimumBatteryTime,
           times.maximumBatteryTime, times.timeUntilCharged);
    printf("voltage %d\n", (int)GetBatteryVoltage(0));
    memset(&wt, 0x55, sizeof(wt));
    GetWakeupTimer(&wt);
    printf("wakeup timer %lu %d\n", wt.wakeTime, wt.wakeEnabled);
    long ticks = IdleUpdate();
    printf("idle update %ld\n", ticks);
    return 0;
}
