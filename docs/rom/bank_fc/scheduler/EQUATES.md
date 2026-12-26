# Scheduler Equates

| Property | Value |
|----------|-------|
| Component | Scheduler Equates |
| Source Files | Apple IIGS ROM (bank $FC toolbox) |
| Address Range | $FCD000 - $FCD7FF |
| Size | 2,048 bytes |


Source: Apple IIGS ROM (bank $FC toolbox)
ROM Banks: $FC (Tool #07)
Verified against: Apple IIGS ROM

## Tool Information

| Equate | Value | Description |
|--------|-------|-------------|
| SchedulerTool | $07 | Scheduler tool number |
| SCH_DISPATCH | $E10700 | Toolbox dispatch entry |

## Function Numbers

| Equate | Value | Function |
|--------|-------|----------|
| _SchBootInit | $0107 | Boot initialization (ROM only) |
| _SchStartUp | $0207 | Initialize for application |
| _SchShutDown | $0307 | Release resources |
| _SchVersion | $0407 | Get version |
| _SchReset | $0507 | Reset scheduler |
| _SchStatus | $0607 | Get status |
| _SchAddTask | $0907 | Add heartbeat task |
| _SchDelTask | $0A07 | Remove heartbeat task |
| _SchDefer | $0B07 | Schedule deferred task |

## Task Record Offsets

| Equate | Offset | Size | Description |
|--------|--------|------|-------------|
| taskNext | $00 | 4 | Pointer to next task |
| taskPeriod | $04 | 2 | Heartbeats between executions |
| taskCount | $06 | 2 | Current countdown |
| taskProc | $08 | 4 | Task procedure pointer |
| taskData | $0C | 4 | User data for task |
| taskRecSize | $10 | - | Total record size (16 bytes) |

## Task Flags (in taskPeriod high byte)

| Equate | Value | Bit | Description |
|--------|-------|-----|-------------|
| taskActive | $8000 | 15 | Task is active |
| taskDeferred | $4000 | 14 | One-shot deferred task |
| taskPeriodMask | $3FFF | 13-0 | Period value mask |

## System Timing Constants

| Equate | Value | Description |
|--------|-------|-------------|
| HB_PER_SEC | 60 | Heartbeats per second |
| HB_PERIOD_MS | 16 | Milliseconds per heartbeat (~16.67) |
| MIN_PERIOD | 1 | Minimum task period |
| MAX_PERIOD | $3FFF | Maximum task period (16383 HB ≈ 4.5 min) |

## Common Periods

| Equate | Value | Actual Rate |
|--------|-------|-------------|
| PERIOD_60HZ | 1 | 60 Hz (every heartbeat) |
| PERIOD_30HZ | 2 | 30 Hz |
| PERIOD_20HZ | 3 | 20 Hz |
| PERIOD_10HZ | 6 | 10 Hz |
| PERIOD_1HZ | 60 | 1 Hz (once per second) |
| PERIOD_HALFSEC | 30 | 2 Hz (twice per second) |

## Error Codes

| Equate | Value | Description |
|--------|-------|-------------|
| schBadTask | $0701 | Invalid task record pointer |
| schNotFound | $0702 | Task not in queue |
| schQueueFull | $0703 | Maximum tasks exceeded |
| schNotStarted | $0704 | Scheduler not started |

## System Globals (Bank $E1)

| Equate | Address | Description |
|--------|---------|-------------|
| SchTaskHead | $E11700 | Head of task linked list |
| SchTaskCount | $E11704 | Number of active tasks |
| SchHeartbeat | $E11706 | Global heartbeat counter |
| SchStarted | $E11708 | Scheduler started flag |

## Maximum Limits

| Equate | Value | Description |
|--------|-------|-------------|
| MAX_TASKS | 32 | Maximum simultaneous tasks |
| MAX_DEFERRED | 16 | Maximum deferred tasks |

## VBL Integration

| Equate | Address | Description |
|--------|---------|-------------|
| VBL_VECTOR | $E100A8 | VBL interrupt vector |
| SCH_VBL_HOOK | $FC2100 | Scheduler's VBL handler |