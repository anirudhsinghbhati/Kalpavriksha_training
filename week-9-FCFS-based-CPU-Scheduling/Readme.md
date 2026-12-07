# FCFS Operating System Process Scheduler

## Terminal Instructions

### Step 1: Enter Process Details

The program will display:

```text
=============================================
   FCFS OPERATING SYSTEM PROCESS SCHEDULER
=============================================

Enter process details.
Format: NAME PID CPU_BURST IO_START IO_DURATION
Use - - or 0 0 when process has no I/O.
Enter DONE when finished.

Process>
```

Enter process details using the following format:

```text
NAME PID CPU_BURST IO_START IO_DURATION
```

**Example:**

```text
Process> server 201 12 5 3
Process> db 202 6 - -
Process> cache 203 7 3 2
```

- `NAME`: Process name.
- `PID`: Unique process ID.
- `CPU_BURST`: Total CPU execution time.
- `IO_START`: Time after which the process requests I/O.
- `IO_DURATION`: Total I/O duration.

For processes without I/O, enter `- -` or `0 0`.

After entering all processes, type:

```text
Process> DONE
```

### Step 2: Schedule KILL Events

The program displays the process information and asks for KILL events.

```text
Enter KILL events.
Format: KILL PID TIME
Enter DONE when finished.

Command>
```

To schedule process termination, use:

```text
KILL PID TIME
```

**Example:**

```text
Command> KILL 201 4
```

This terminates process 201 at simulation time 4.

You can schedule multiple KILL events.

After entering all events, type:

```text
Command> DONE
```

### Step 3: Observe CPU Scheduling

The simulator starts executing processes using FCFS scheduling.

Example:

```text
========== FCFS SCHEDULER STARTED ==========

[Time 0] CPU executing server (PID: 201).
[Time 1] PID: 201 | CPU remaining: 11
[Time 2] PID: 201 | CPU remaining: 10
```

The terminal displays:

- CPU execution progress.
- Remaining CPU burst time.
- Process KILL events.
- I/O requests.
- I/O completion.
- Process termination.

The simulation advances one time unit per second.

### Step 4: View Final Results

After all processes finish or are killed, the program displays the final scheduling statistics.

Example:

```text
========================================================================================
PID      NAME         CPU      IO       STATUS           TURNAROUND   WAITING
========================================================================================
201      server       12       3        KILLED at 4       -            -
202      db           6        0        OK                10           4
203      cache        7        2        OK                19           12
========================================================================================
```

**Output Fields:**

- `PID`: Process ID.
- `NAME`: Process name.
- `CPU`: Total CPU burst time.
- `IO`: I/O duration.
- `STATUS`: OK for completed processes or KILLED for forcibly terminated processes.
- `TURNAROUND`: Turnaround time.
- `WAITING`: Waiting time.

## Important Notes

- All processes arrive at time 0.
- Process IDs must be unique.
- CPU burst time must be positive.
- I/O start time and duration must both be zero or both be positive.
- KILL events are executed at the beginning of their specified simulation time.
- The simulation runs until all processes are terminated.

## Input Example (Complete)

```text
server 201 12 5 3
db 202 6 - -
cache 203 7 3 2
DONE
KILL 201 4
DONE
```