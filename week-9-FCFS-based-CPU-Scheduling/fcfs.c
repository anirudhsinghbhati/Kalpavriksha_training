
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <limits.h>
#include <errno.h>

#ifdef _WIN32
#include <windows.h>
#else
#include <unistd.h>
#endif

#define HASH_TABLE_SIZE 101
#define MAX_NAME_LENGTH 50
#define MAX_INPUT_LENGTH 256
#define MAX_TIME 1000000
#define MIN_PID 1

typedef enum
{
    READY,
    RUNNING,
    WAITING,
    TERMINATED,
    KILLED
} ProcessState;

typedef struct Process
{
    int pid;

    char name[MAX_NAME_LENGTH];

    int totalBurstTime;
    int remainingBurstTime;

    int ioStartTime;
    int ioDuration;
    int ioRemainingTime;

    int executedCpuTime;
    int totalIoTime;

    int waitingTime;

    int completionTime;
    int turnaroundTime;
    int killedAt;

    bool ioStarted;
    bool ioCompleted;

    ProcessState state;

    struct Process *hashNext;

} Process;

typedef struct QueueNode
{
    Process *process;

    struct QueueNode *next;

} QueueNode;

typedef struct
{
    QueueNode *front;
    QueueNode *rear;

    int size;

} Queue;

typedef struct KillEvent
{
    int pid;
    int killTime;

    struct KillEvent *next;

} KillEvent;

Process *hashTable[HASH_TABLE_SIZE];

Queue readyQueue;
Queue waitingQueue;
Queue terminatedQueue;

KillEvent *killEvents = NULL;

Process *runningProcess = NULL;

int systemClock = 0;
int processCount = 0;

void delayOneSecond()
{
#ifdef _WIN32
    Sleep(1000);
#else
    sleep(1);
#endif
}

bool readLine(char *buffer, int bufferSize)
{
    if (fgets(buffer, bufferSize, stdin) == NULL)
    {
        return false;
    }

    if (strchr(buffer, '\n') == NULL && !feof(stdin))
    {
        int character;

        while ((character = getchar()) != '\n' &&
               character != EOF)
        {
        }

        return false;
    }

    buffer[strcspn(buffer, "\r\n")] = '\0';

    return true;
}

bool parseInteger(const char *input, int *result)
{
    char *endPointer;

    long parsedValue;

    errno = 0;

    parsedValue = strtol(input, &endPointer, 10);

    if (input == endPointer)
    {
        return false;
    }

    if (errno == ERANGE ||
        parsedValue < INT_MIN ||
        parsedValue > INT_MAX)
    {
        return false;
    }

    while (*endPointer == ' ' || *endPointer == '\t')
    {
        endPointer++;
    }

    if (*endPointer != '\0')
    {
        return false;
    }

    *result = (int)parsedValue;

    return true;
}

unsigned int hashFunction(int pid)
{
    return (unsigned int)pid % HASH_TABLE_SIZE;
}

Process *searchProcess(int pid)
{
    unsigned int index = hashFunction(pid);

    Process *currentProcess = hashTable[index];

    while (currentProcess != NULL)
    {
        if (currentProcess->pid == pid)
        {
            return currentProcess;
        }

        currentProcess = currentProcess->hashNext;
    }

    return NULL;
}

bool insertProcess(Process *process)
{
    if (process == NULL)
    {
        return false;
    }

    if (searchProcess(process->pid) != NULL)
    {
        return false;
    }

    unsigned int index = hashFunction(process->pid);

    process->hashNext = hashTable[index];

    hashTable[index] = process;

    return true;
}

void removeProcess(int pid)
{
    unsigned int index = hashFunction(pid);

    Process *currentProcess = hashTable[index];

    Process *previousProcess = NULL;

    while (currentProcess != NULL)
    {
        if (currentProcess->pid == pid)
        {
            if (previousProcess == NULL)
            {
                hashTable[index] = currentProcess->hashNext;
            }
            else
            {
                previousProcess->hashNext = currentProcess->hashNext;
            }

            return;
        }

        previousProcess = currentProcess;

        currentProcess = currentProcess->hashNext;
    }
}

void initializeQueue(Queue *queue)
{
    queue->front = NULL;

    queue->rear = NULL;

    queue->size = 0;
}

bool enqueue(Queue *queue, Process *process)
{
    QueueNode *newNode = malloc(sizeof(QueueNode));

    if (newNode == NULL)
    {
        return false;
    }

    newNode->process = process;

    newNode->next = NULL;

    if (queue->rear == NULL)
    {
        queue->front = newNode;

        queue->rear = newNode;
    }
    else
    {
        queue->rear->next = newNode;

        queue->rear = newNode;
    }

    queue->size++;

    return true;
}

Process *dequeue(Queue *queue)
{
    if (queue->front == NULL)
    {
        return NULL;
    }

    QueueNode *removedNode = queue->front;

    Process *process = removedNode->process;

    queue->front = removedNode->next;

    if (queue->front == NULL)
    {
        queue->rear = NULL;
    }

    free(removedNode);

    queue->size--;

    return process;
}

bool removeFromQueue(Queue *queue, int pid)
{
    QueueNode *currentNode = queue->front;

    QueueNode *previousNode = NULL;

    while (currentNode != NULL)
    {
        if (currentNode->process->pid == pid)
        {
            if (previousNode == NULL)
            {
                queue->front = currentNode->next;
            }
            else
            {
                previousNode->next = currentNode->next;
            }

            if (queue->rear == currentNode)
            {
                queue->rear = previousNode;
            }

            free(currentNode);

            queue->size--;

            return true;
        }

        previousNode = currentNode;

        currentNode = currentNode->next;
    }

    return false;
}

bool validateProcessInput(
    const char *name,
    int pid,
    int burstTime,
    int ioStartTime,
    int ioDuration)
{
    if (name == NULL ||
        strlen(name) == 0 ||
        strlen(name) >= MAX_NAME_LENGTH)
    {
        printf("Error: Invalid process name.\n");

        return false;
    }

    if (pid < MIN_PID)
    {
        printf("Error: PID must be positive.\n");

        return false;
    }

    if (burstTime <= 0 || burstTime > MAX_TIME)
    {
        printf("Error: Invalid CPU burst time.\n");

        return false;
    }

    if (ioStartTime == 0 && ioDuration == 0)
    {
        return true;
    }

    if (ioStartTime <= 0 || ioStartTime >= burstTime)
    {
        printf("Error: I/O start time must be between 1 and CPU burst time - 1.\n");

        return false;
    }

    if (ioDuration <= 0 || ioDuration > MAX_TIME)
    {
        printf("Error: I/O duration must be positive.\n");

        return false;
    }

    return true;
}

Process *createProcess(
    const char *name,
    int pid,
    int burstTime,
    int ioStartTime,
    int ioDuration)
{
    Process *newProcess = malloc(sizeof(Process));

    if (newProcess == NULL)
    {
        return NULL;
    }

    memset(newProcess, 0, sizeof(Process));

    newProcess->pid = pid;

    snprintf(newProcess->name,
             sizeof(newProcess->name),
             "%s",
             name);

    newProcess->totalBurstTime = burstTime;

    newProcess->remainingBurstTime = burstTime;

    newProcess->ioStartTime = ioStartTime;

    newProcess->ioDuration = ioDuration;

    newProcess->completionTime = -1;

    newProcess->turnaroundTime = -1;

    newProcess->killedAt = -1;

    newProcess->state = READY;

    return newProcess;
}

bool addProcess(
    const char *name,
    int pid,
    int burstTime,
    int ioStartTime,
    int ioDuration)
{
    if (!validateProcessInput(
            name,
            pid,
            burstTime,
            ioStartTime,
            ioDuration))
    {
        return false;
    }

    if (searchProcess(pid) != NULL)
    {
        printf("Error: PID %d already exists.\n", pid);

        return false;
    }

    Process *newProcess = createProcess(
        name,
        pid,
        burstTime,
        ioStartTime,
        ioDuration);

    if (newProcess == NULL)
    {
        printf("Memory allocation failed.\n");

        return false;
    }

    if (!insertProcess(newProcess))
    {
        free(newProcess);

        return false;
    }

    if (!enqueue(&readyQueue, newProcess))
    {
        removeProcess(pid);

        free(newProcess);

        printf("Failed to insert process into Ready Queue.\n");

        return false;
    }

    processCount++;

    printf("Process %s (PID: %d) added successfully.\n",
           name,
           pid);

    return true;
}

bool scheduleKill(int pid, int killTime)
{
    Process *process = searchProcess(pid);

    if (process == NULL)
    {
        printf("Error: PID %d does not exist.\n", pid);

        return false;
    }

    if (process->state == TERMINATED ||
        process->state == KILLED)
    {
        printf("Error: Process is already terminated.\n");

        return false;
    }

    if (killTime < 0 || killTime > MAX_TIME)
    {
        printf("Error: Invalid kill time.\n");

        return false;
    }

    KillEvent *newEvent = malloc(sizeof(KillEvent));

    if (newEvent == NULL)
    {
        printf("Memory allocation failed.\n");

        return false;
    }

    newEvent->pid = pid;

    newEvent->killTime = killTime;

    newEvent->next = NULL;

    if (killEvents == NULL ||
        killTime < killEvents->killTime)
    {
        newEvent->next = killEvents;

        killEvents = newEvent;
    }
    else
    {
        KillEvent *currentEvent = killEvents;

        while (currentEvent->next != NULL &&
               currentEvent->next->killTime <= killTime)
        {
            currentEvent = currentEvent->next;
        }

        newEvent->next = currentEvent->next;

        currentEvent->next = newEvent;
    }

    printf("KILL event scheduled for PID %d at time %d.\n",
           pid,
           killTime);

    return true;
}

void terminateProcess(
    Process *process,
    int completionTime,
    bool killed)
{
    if (process == NULL ||
        process->state == TERMINATED ||
        process->state == KILLED)
    {
        return;
    }

    removeFromQueue(&readyQueue, process->pid);

    removeFromQueue(&waitingQueue, process->pid);

    if (runningProcess == process)
    {
        runningProcess = NULL;
    }

    if (killed)
    {
        process->state = KILLED;

        process->completionTime = -1;

        process->turnaroundTime = -1;

        process->waitingTime = -1;

        process->killedAt = completionTime;

        printf("[Time %d] Process %s (PID: %d) killed.\n",
               completionTime,
               process->name,
               process->pid);
    }
    else
    {
        process->state = TERMINATED;

        process->completionTime = completionTime;

        process->turnaroundTime = completionTime;

        process->waitingTime =
            process->turnaroundTime - process->totalBurstTime;

        printf("[Time %d] Process %s (PID: %d) completed.\n",
               completionTime,
               process->name,
               process->pid);
    }

    if (!enqueue(&terminatedQueue, process))
    {
        printf("Error: Unable to insert process into Terminated Queue.\n");

        exit(EXIT_FAILURE);
    }
}

void processKillEvents()
{
    while (killEvents != NULL &&
           killEvents->killTime <= systemClock)
    {
        KillEvent *currentEvent = killEvents;

        Process *process = searchProcess(currentEvent->pid);

        if (process != NULL &&
            process->state != TERMINATED &&
            process->state != KILLED)
        {
            printf("\n[Time %d] KILL event received for PID %d.\n",
                   systemClock,
                   currentEvent->pid);

            terminateProcess(
                process,
                systemClock,
                true);
        }

        killEvents = killEvents->next;

        free(currentEvent);
    }
}

void updateWaitingProcesses()
{
    QueueNode *currentNode = waitingQueue.front;

    while (currentNode != NULL)
    {
        Process *process = currentNode->process;

        process->ioRemainingTime--;

        process->totalIoTime++;

        currentNode = currentNode->next;
    }
}

void completeIoOperations()
{
    QueueNode *currentNode = waitingQueue.front;

    while (currentNode != NULL)
    {
        QueueNode *nextNode = currentNode->next;

        Process *process = currentNode->process;

        if (process->ioRemainingTime <= 0)
        {
            removeFromQueue(&waitingQueue, process->pid);

            process->ioCompleted = true;

            process->state = READY;

            if (!enqueue(&readyQueue, process))
            {
                printf("Memory allocation failed while returning PID %d to Ready Queue.\n",
                       process->pid);

                exit(EXIT_FAILURE);
            }

            printf("[Time %d] I/O completed for PID %d. Moved to Ready Queue.\n",
                   systemClock + 1,
                   process->pid);
        }

        currentNode = nextNode;
    }
}

void startIoOperation(Process *process)
{
    process->state = WAITING;

    process->ioRemainingTime = process->ioDuration;

    process->ioStarted = true;

    if (!enqueue(&waitingQueue, process))
    {
        printf("Memory allocation failed while inserting PID %d into Waiting Queue.\n",
               process->pid);

        exit(EXIT_FAILURE);
    }

    printf("[Time %d] PID %d requested I/O. Moved to Waiting Queue.\n",
           systemClock,
           process->pid);
}

void executeCpuTick()
{
    if (runningProcess == NULL)
    {
        return;
    }

    runningProcess->remainingBurstTime--;

    runningProcess->executedCpuTime++;

    printf("[Time %d] PID: %d | CPU remaining: %d\n",
           systemClock + 1,
           runningProcess->pid,
           runningProcess->remainingBurstTime);
}

void selectNextProcess()
{
    if (runningProcess != NULL ||
        readyQueue.front == NULL)
    {
        return;
    }

    runningProcess = dequeue(&readyQueue);

    if (runningProcess != NULL)
    {
        runningProcess->state = RUNNING;

        printf("\n[Time %d] CPU executing %s (PID: %d).\n",
               systemClock,
               runningProcess->name,
               runningProcess->pid);
    }
}

void executeSimulationTick()
{
    updateWaitingProcesses();

    executeCpuTick();

    systemClock++;

    completeIoOperations();

    if (runningProcess != NULL &&
        !runningProcess->ioStarted &&
        runningProcess->ioDuration > 0 &&
        runningProcess->executedCpuTime == runningProcess->ioStartTime)
    {
        Process *blockedProcess = runningProcess;

        runningProcess = NULL;

        startIoOperation(blockedProcess);

        return;
    }

    if (runningProcess != NULL &&
        runningProcess->remainingBurstTime == 0)
    {
        Process *completedProcess = runningProcess;

        terminateProcess(
            completedProcess,
            systemClock,
            false);
    }
}

void runScheduler()
{
    printf("\n========== FCFS SCHEDULER STARTED ==========\n");

    while (terminatedQueue.size < processCount)
    {
        processKillEvents();

        selectNextProcess();

        if (runningProcess == NULL &&
            readyQueue.front == NULL &&
            waitingQueue.front == NULL)
        {
            printf("No active processes remaining.\n");

            break;
        }

        delayOneSecond();

        executeSimulationTick();
    }

    printf("\n========== FCFS SCHEDULER FINISHED ==========\n");
}

const char *getStateName(ProcessState state)
{
    switch (state)
    {
        case READY:
            return "READY";

        case RUNNING:
            return "RUNNING";

        case WAITING:
            return "WAITING";

        case TERMINATED:
            return "TERMINATED";

        case KILLED:
            return "KILLED";

        default:
            return "UNKNOWN";
    }
}

void displayProcesses()
{
    printf("\n");

    printf("================================================================\n");

    printf("%-8s %-15s %-12s %-12s\n",
           "PID",
           "NAME",
           "STATE",
           "CPU BURST");

    printf("================================================================\n");

    for (int bucketIndex = 0;
         bucketIndex < HASH_TABLE_SIZE;
         bucketIndex++)
    {
        Process *currentProcess = hashTable[bucketIndex];

        while (currentProcess != NULL)
        {
            printf("%-8d %-15s %-12s %-12d\n",
                   currentProcess->pid,
                   currentProcess->name,
                   getStateName(currentProcess->state),
                   currentProcess->totalBurstTime);

            currentProcess = currentProcess->hashNext;
        }
    }

    printf("================================================================\n");
}

void displayFinalResults()
{
    printf("\n");

    printf("========================================================================================\n");

    printf("%-8s %-12s %-8s %-8s %-16s %-12s %-10s\n",
           "PID",
           "NAME",
           "CPU",
           "IO",
           "STATUS",
           "TURNAROUND",
           "WAITING");

    printf("========================================================================================\n");

    QueueNode *currentNode = terminatedQueue.front;

    while (currentNode != NULL)
    {
        Process *process = currentNode->process;

        char status[40];

        if (process->state == KILLED)
        {
            snprintf(status,
                     sizeof(status),
                     "KILLED at %d",
                     process->killedAt);

            printf("%-8d %-12s %-8d %-8d %-16s %-12s %-10s\n",
                   process->pid,
                   process->name,
                   process->totalBurstTime,
                   process->ioDuration,
                   status,
                   "-",
                   "-");
        }
        else
        {
            printf("%-8d %-12s %-8d %-8d %-16s %-12d %-10d\n",
                   process->pid,
                   process->name,
                   process->totalBurstTime,
                   process->ioDuration,
                   "OK",
                   process->turnaroundTime,
                   process->waitingTime);
        }

        currentNode = currentNode->next;
    }

    printf("========================================================================================\n");

    printf("Total simulation time: %d\n", systemClock);
}

bool parseProcessInput(
    char *input,
    char *name,
    int *pid,
    int *burstTime,
    int *ioStartTime,
    int *ioDuration)
{
    char *tokens[6];

    int tokenCount = 0;

    char *token = strtok(input, " \t");

    while (token != NULL && tokenCount < 6)
    {
        tokens[tokenCount] = token;

        tokenCount++;

        token = strtok(NULL, " \t");
    }

    if (tokenCount != 5)
    {
        return false;
    }

    if (strlen(tokens[0]) >= MAX_NAME_LENGTH)
    {
        return false;
    }

    strcpy(name, tokens[0]);

    if (!parseInteger(tokens[1], pid) ||
        !parseInteger(tokens[2], burstTime))
    {
        return false;
    }

    if (strcmp(tokens[3], "-") == 0 &&
        strcmp(tokens[4], "-") == 0)
    {
        *ioStartTime = 0;

        *ioDuration = 0;
    }
    else
    {
        if (!parseInteger(tokens[3], ioStartTime) ||
            !parseInteger(tokens[4], ioDuration))
        {
            return false;
        }
    }

    return true;
}

bool parseKillInput(
    char *input,
    int *pid,
    int *killTime)
{
    char *tokens[4];

    int tokenCount = 0;

    char *token = strtok(input, " \t");

    while (token != NULL && tokenCount < 4)
    {
        tokens[tokenCount] = token;

        tokenCount++;

        token = strtok(NULL, " \t");
    }

    if (tokenCount != 3)
    {
        return false;
    }

    if (strcmp(tokens[0], "KILL") != 0)
    {
        return false;
    }

    if (!parseInteger(tokens[1], pid) ||
        !parseInteger(tokens[2], killTime))
    {
        return false;
    }

    return true;
}

void inputProcesses()
{
    char inputBuffer[MAX_INPUT_LENGTH];

    char processName[MAX_NAME_LENGTH];

    int pid;
    int burstTime;
    int ioStartTime;
    int ioDuration;

    printf("\nEnter process details.\n");

    printf("Format: NAME PID CPU_BURST IO_START IO_DURATION\n");

    printf("Use - - or 0 0 when process has no I/O.\n");

    printf("Enter DONE when finished.\n\n");

    while (true)
    {
        printf("Process> ");

        if (!readLine(inputBuffer, sizeof(inputBuffer)))
        {
            if (feof(stdin))
            {
                break;
            }

            printf("Invalid or oversized input. Try again.\n");

            continue;
        }

        if (strcmp(inputBuffer, "DONE") == 0)
        {
            break;
        }

        if (!parseProcessInput(
                inputBuffer,
                processName,
                &pid,
                &burstTime,
                &ioStartTime,
                &ioDuration))
        {
            printf("Invalid format. Example: chrome 101 10 4 3\n");

            continue;
        }

        addProcess(
            processName,
            pid,
            burstTime,
            ioStartTime,
            ioDuration);
    }
}

void inputKillEvents()
{
    char inputBuffer[MAX_INPUT_LENGTH];

    int pid;
    int killTime;

    printf("\nEnter KILL events.\n");

    printf("Format: KILL PID TIME\n");

    printf("Enter DONE when finished.\n\n");

    while (true)
    {
        printf("Command> ");

        if (!readLine(inputBuffer, sizeof(inputBuffer)))
        {
            if (feof(stdin))
            {
                break;
            }

            printf("Invalid or oversized input. Try again.\n");

            continue;
        }

        if (strcmp(inputBuffer, "DONE") == 0)
        {
            break;
        }

        if (!parseKillInput(
                inputBuffer,
                &pid,
                &killTime))
        {
            printf("Invalid command. Example: KILL 102 7\n");

            continue;
        }

        scheduleKill(pid, killTime);
    }
}

void freeQueue(Queue *queue)
{
    QueueNode *currentNode = queue->front;

    while (currentNode != NULL)
    {
        QueueNode *nextNode = currentNode->next;

        free(currentNode);

        currentNode = nextNode;
    }

    queue->front = NULL;

    queue->rear = NULL;

    queue->size = 0;
}

void cleanup()
{
    freeQueue(&readyQueue);

    freeQueue(&waitingQueue);

    freeQueue(&terminatedQueue);

    for (int bucketIndex = 0;
         bucketIndex < HASH_TABLE_SIZE;
         bucketIndex++)
    {
        Process *currentProcess = hashTable[bucketIndex];

        while (currentProcess != NULL)
        {
            Process *nextProcess = currentProcess->hashNext;

            free(currentProcess);

            currentProcess = nextProcess;
        }

        hashTable[bucketIndex] = NULL;
    }

    while (killEvents != NULL)
    {
        KillEvent *nextEvent = killEvents->next;

        free(killEvents);

        killEvents = nextEvent;
    }

    runningProcess = NULL;
}

int main()
{
    initializeQueue(&readyQueue);

    initializeQueue(&waitingQueue);

    initializeQueue(&terminatedQueue);

    memset(hashTable, 0, sizeof(hashTable));

    printf("\n");

    printf("=============================================\n");

    printf("   FCFS OPERATING SYSTEM PROCESS SCHEDULER\n");

    printf("=============================================\n");

    inputProcesses();

    if (processCount == 0)
    {
        printf("\nNo processes available for scheduling.\n");

        cleanup();

        return 0;
    }

    displayProcesses();

    inputKillEvents();

    runScheduler();

    displayFinalResults();

    cleanup();

    return 0;
}
