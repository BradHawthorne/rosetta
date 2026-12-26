# Scheduler Function Address Map

| Property | Value |
|----------|-------|
| Component | Scheduler Function Address Map |
| Tool Number | $07 |
| Address Range | $FCD000 - $FCD7FF |
| Size | 2,048 bytes |
| Source Files | Apple IIGS ROM (bank $FC toolbox) |


Source: Apple IIGS ROM (bank $FC toolbox)
ROM: Apple IIGS ROM
Tool Number: $07

## Dispatch Entry

| Address | Label | Description |
|---------|-------|-------------|
| $E10700 | SCH_DISPATCH | Scheduler toolbox dispatch |

## Boot/Startup Functions ($FC2000-$FC21FF)

| Address | Label | Function # | Description |
|---------|-------|------------|-------------|
| $FC2000 | SchBootInit | $0107 | Cold boot initialization |
| $FC2020 | InitTaskList | - | Create empty task list |
| $FC2040 | InstallVBLHook | - | Hook VBL interrupt |
| $FC2080 | SchStartUp | $0207 | Initialize for application |
| $FC20C0 | SchShutDown | $0307 | Release resources |
| $FC20E0 | RemoveAppTasks | - | Remove tasks for caller |
| $FC2100 | SchVersion | $0407 | Return version |
| $FC2120 | SchReset | $0507 | Reset scheduler |
| $FC2140 | SchStatus | $0607 | Return status |

## Task Management ($FC2200-$FC25FF)

| Address | Label | Function # | Description |
|---------|-------|------------|-------------|
| $FC2200 | SchAddTask | $0907 | Add task to queue |
| $FC2220 | ValidateTaskRec | - | Validate task record |
| $FC2260 | InsertTask | - | Insert into sorted list |
| $FC22A0 | SchDelTask | $0A07 | Remove task from queue |
| $FC22C0 | FindTask | - | Search for task in list |
| $FC2300 | UnlinkTask | - | Remove from linked list |
| $FC2340 | SchDefer | $0B07 | Schedule deferred task |
| $FC2380 | AllocDeferRec | - | Allocate deferred record |
| $FC23C0 | InsertDeferred | - | Add to deferred queue |

## Heartbeat Handler ($FC2600-$FC27FF)

| Address | Label | Function # | Description |
|---------|-------|------------|-------------|
| $FC2600 | HeartbeatHandler | - | Main VBL interrupt handler |
| $FC2620 | IncrementHB | - | Increment heartbeat counter |
| $FC2640 | WalkTaskList | - | Process all tasks |
| $FC2680 | DecrementCount | - | Decrement task counters |
| $FC26C0 | ExecuteTask | - | Call ready task procedure |
| $FC2700 | ResetTaskCount | - | Reset counter to period |
| $FC2740 | ProcessDeferred | - | Handle deferred tasks |
| $FC2780 | RemoveDeferred | - | Remove completed deferred |
| $FC27C0 | ChainVBL | - | Chain to previous VBL handler |

## Interrupt Context Notes

The HeartbeatHandler runs with interrupts disabled:

```asm
HeartbeatHandler
                PHP             ; Save processor status
                SEI             ; Ensure interrupts off
                PHB             ; Save bank
                PHD             ; Save direct page
                PHA
                PHX
                PHY

                ; Set up our environment
                PHK
                PLB             ; DBR = PBR (ROM bank)
                LDA #$0000
                TCD             ; Direct page = $0000

                ; Walk task list, execute ready tasks
                JSR WalkTaskList

                ; Restore and chain
                PLY
                PLX
                PLA
                PLD
                PLB
                PLP
                JML [OldVBLVector]  ; Chain to previous
```

## Calling Convention

Standard toolbox calling convention:

1. Push parameters right-to-left
2. Push space for results
3. `LDX #$xxYY` (function number)
4. `JSL $E10000`
5. Pull results
6. Check A/carry for errors

**Example - SchAddTask:**
```asm
        PushLong #MyTaskRecord  ; Task record pointer
        LDX #$0907              ; _SchAddTask
        JSL $E10000
        BCS @Error
```

**Example - SchDefer:**
```asm
        PushWord #60            ; Delay (60 heartbeats = 1 sec)
        PushLong #MyProc        ; Procedure to call
        PushLong #MyData        ; User data
        LDX #$0B07              ; _SchDefer
        JSL $E10000
        BCS @Error
```