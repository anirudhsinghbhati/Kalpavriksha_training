
#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <pthread.h>
#include <errno.h>
#include <limits.h>
#include <ctype.h>
#include <string.h>

#define MAX_ELEMENTS 100000
#define MAX_THREADS 10
#define MAX_CAPACITY 1000
#define INPUT_SIZE 128

typedef struct
{
    int *buffer;
    int capacity;
    int front;
    int rear;
    int count;

    long long totalConsumed;
    long long totalSum;

    bool productionFinished;

    pthread_mutex_t mutex;
    pthread_cond_t notFull;
    pthread_cond_t notEmpty;

} SharedBuffer;


typedef struct
{
    SharedBuffer *sharedBuffer;
    int *values;
    int elementCount;

} ProducerArgument;

bool readConfiguration(
    int *numberOfElements,
    int *numberOfProducers,
    int *numberOfConsumers,
    int *bufferCapacity)
{
    char input[INPUT_SIZE];

    printf("Enter N P C S: ");

    if (fgets(input, sizeof(input), stdin) == NULL)
    {
        return false;
    }

    char *token = strtok(input, " \t\n");
    int values[4];
    int count = 0;

    while (token != NULL && count < 4)
    {
        char *endPointer;
        errno = 0;

        long value = strtol(token, &endPointer, 10);

        if (errno == ERANGE ||
            endPointer == token ||
            *endPointer != '\0' ||
            value < 1 ||
            value > INT_MAX)
        {
            return false;
        }

        values[count++] = (int)value;

        token = strtok(NULL, " \t\n");
    }

    if (count != 4 || token != NULL)
    {
        return false;
    }

    if (values[0] > MAX_ELEMENTS ||
        values[1] > MAX_THREADS ||
        values[2] > MAX_THREADS ||
        values[3] > MAX_CAPACITY)
    {
        return false;
    }

    *numberOfElements = values[0];
    *numberOfProducers = values[1];
    *numberOfConsumers = values[2];
    *bufferCapacity = values[3];

    return true;
}


bool readPositiveInteger(
    const char *message,
    int *result,
    int minimum,
    int maximum)
{
    char input[INPUT_SIZE];

    printf("%s", message);

    if (fgets(input, sizeof(input), stdin) == NULL)
    {
        return false;
    }

    if (strchr(input, '\n') == NULL && !feof(stdin))
    {
        int character;

        while ((character = getchar()) != '\n' &&
               character != EOF)
        {
        }

        return false;
    }

    char *endPointer;
    errno = 0;

    long value = strtol(input, &endPointer, 10);

    while (isspace((unsigned char)*endPointer))
    {
        endPointer++;
    }

    if (errno == ERANGE ||
        endPointer == input ||
        *endPointer != '\0' ||
        value < minimum ||
        value > maximum)
    {
        return false;
    }

    *result = (int)value;

    return true;
}


bool readInputValues(int *inputValues, int numberOfElements)
{
    printf("Enter %d positive integers:\n", numberOfElements);

    for (int index = 0; index < numberOfElements; index++)
    {
        if (!readPositiveInteger(
                "Value: ",
                &inputValues[index],
                1,
                INT_MAX))
        {
            return false;
        }
    }

    return true;
}

bool initializeBuffer(SharedBuffer *sharedBuffer, int capacity)
{
    sharedBuffer->buffer = malloc(capacity * sizeof(int));

    if (sharedBuffer->buffer == NULL)
    {
        return false;
    }

    sharedBuffer->capacity = capacity;
    sharedBuffer->front = 0;
    sharedBuffer->rear = -1;
    sharedBuffer->count = 0;

    sharedBuffer->totalConsumed = 0;
    sharedBuffer->totalSum = 0;

    sharedBuffer->productionFinished = false;

    if (pthread_mutex_init(&sharedBuffer->mutex, NULL) != 0)
    {
        free(sharedBuffer->buffer);
        sharedBuffer->buffer = NULL;
        return false;
    }

    if (pthread_cond_init(&sharedBuffer->notFull, NULL) != 0)
    {
        pthread_mutex_destroy(&sharedBuffer->mutex);

        free(sharedBuffer->buffer);
        sharedBuffer->buffer = NULL;

        return false;
    }

    if (pthread_cond_init(&sharedBuffer->notEmpty, NULL) != 0)
    {
        pthread_cond_destroy(&sharedBuffer->notFull);
        pthread_mutex_destroy(&sharedBuffer->mutex);

        free(sharedBuffer->buffer);
        sharedBuffer->buffer = NULL;

        return false;
    }

    return true;
}

bool insert(SharedBuffer *sharedBuffer, int value)
{
    pthread_mutex_lock(&sharedBuffer->mutex);

    while (sharedBuffer->count == sharedBuffer->capacity &&
           !sharedBuffer->productionFinished)
    {
        pthread_cond_wait(
            &sharedBuffer->notFull,
            &sharedBuffer->mutex
        );
    }

    if (sharedBuffer->productionFinished)
    {
        pthread_mutex_unlock(&sharedBuffer->mutex);
        return false;
    }

    sharedBuffer->rear =
        (sharedBuffer->rear + 1) % sharedBuffer->capacity;

    sharedBuffer->buffer[sharedBuffer->rear] = value;

    sharedBuffer->count++;

    pthread_cond_signal(&sharedBuffer->notEmpty);

    pthread_mutex_unlock(&sharedBuffer->mutex);

    return true;
}

bool removeElement(SharedBuffer *sharedBuffer, int *value)
{
    pthread_mutex_lock(&sharedBuffer->mutex);

    while (sharedBuffer->count == 0 &&
           !sharedBuffer->productionFinished)
    {
        pthread_cond_wait(
            &sharedBuffer->notEmpty,
            &sharedBuffer->mutex
        );
    }

    if (sharedBuffer->count == 0 &&
        sharedBuffer->productionFinished)
    {
        pthread_mutex_unlock(&sharedBuffer->mutex);
        return false;
    }

    *value = sharedBuffer->buffer[sharedBuffer->front];

    sharedBuffer->front =
        (sharedBuffer->front + 1) % sharedBuffer->capacity;

    sharedBuffer->count--;

    pthread_cond_signal(&sharedBuffer->notFull);

    pthread_mutex_unlock(&sharedBuffer->mutex);

    return true;
}

void *produce(void *argument)
{
    ProducerArgument *producerArgument = argument;

    SharedBuffer *sharedBuffer =
        producerArgument->sharedBuffer;

    for (int index = 0;
         index < producerArgument->elementCount;
         index++)
    {
        int value = producerArgument->values[index];

        if (!insert(sharedBuffer, value))
        {
            break;
        }
    }

    return NULL;
}

void *consume(void *argument)
{
    SharedBuffer *sharedBuffer = argument;

    int value;

    while (removeElement(sharedBuffer, &value))
    {
        pthread_mutex_lock(&sharedBuffer->mutex);

        sharedBuffer->totalConsumed++;
        sharedBuffer->totalSum += value;

        pthread_mutex_unlock(&sharedBuffer->mutex);
    }

    return NULL;
}

void assignProducerArguments(
    ProducerArgument producerArguments[],
    SharedBuffer *sharedBuffer,
    int inputValues[],
    int numberOfElements,
    int numberOfProducers)
{
    int baseElements =
        numberOfElements / numberOfProducers;

    int remainingElements =
        numberOfElements % numberOfProducers;

    int currentPosition = 0;

    for (int index = 0; index < numberOfProducers; index++)
    {
        int assignedCount = baseElements;

        if (index < remainingElements)
        {
            assignedCount++;
        }

        producerArguments[index].sharedBuffer = sharedBuffer;

        producerArguments[index].values =
            &inputValues[currentPosition];

        producerArguments[index].elementCount = assignedCount;

        currentPosition += assignedCount;
    }
}


int createConsumerThreads(
    pthread_t consumerThreads[],
    int numberOfConsumers,
    SharedBuffer *sharedBuffer)
{
    int createdCount = 0;

    for (int index = 0; index < numberOfConsumers; index++)
    {
        int status = pthread_create(
            &consumerThreads[index],
            NULL,
            consume,
            sharedBuffer
        );

        if (status != 0)
        {
            fprintf(stderr, "Consumer creation failed: %s\n",
                    strerror(status));

            break;
        }

        createdCount++;
    }

    return createdCount;
}


int createProducerThreads(
    pthread_t producerThreads[],
    ProducerArgument producerArguments[],
    int numberOfProducers)
{
    int createdCount = 0;

    for (int index = 0; index < numberOfProducers; index++)
    {
        int status = pthread_create(
            &producerThreads[index],
            NULL,
            produce,
            &producerArguments[index]
        );

        if (status != 0)
        {
            fprintf(stderr, "Producer creation failed: %s\n",
                    strerror(status));

            break;
        }

        createdCount++;
    }

    return createdCount;
}


void joinProducerThreads(
    pthread_t producerThreads[],
    int producerCount)
{
    for (int index = 0; index < producerCount; index++)
    {
        pthread_join(producerThreads[index], NULL);
    }
}


void joinConsumerThreads(
    pthread_t consumerThreads[],
    int consumerCount)
{
    for (int index = 0; index < consumerCount; index++)
    {
        pthread_join(consumerThreads[index], NULL);
    }
}

void finishProduction(SharedBuffer *sharedBuffer)
{
    pthread_mutex_lock(&sharedBuffer->mutex);

    sharedBuffer->productionFinished = true;

    pthread_cond_broadcast(&sharedBuffer->notEmpty);
    pthread_cond_broadcast(&sharedBuffer->notFull);

    pthread_mutex_unlock(&sharedBuffer->mutex);
}


void displayResults(SharedBuffer *sharedBuffer)
{
    printf("\nTotal elements consumed: %lld\n",
           sharedBuffer->totalConsumed);

    printf("Sum of elements: %lld\n",
           sharedBuffer->totalSum);
}


void destroyBuffer(SharedBuffer *sharedBuffer)
{
    pthread_cond_destroy(&sharedBuffer->notFull);
    pthread_cond_destroy(&sharedBuffer->notEmpty);

    pthread_mutex_destroy(&sharedBuffer->mutex);

    free(sharedBuffer->buffer);
    sharedBuffer->buffer = NULL;
}

int main(void)
{
    int numberOfElements;
    int numberOfProducers;
    int numberOfConsumers;
    int bufferCapacity;

    if (!readConfiguration(
            &numberOfElements,
            &numberOfProducers,
            &numberOfConsumers,
            &bufferCapacity))
    {
        printf("Invalid configuration.\n");
        return EXIT_FAILURE;
    }

    int *inputValues = malloc(
        numberOfElements * sizeof(int)
    );

    if (inputValues == NULL)
    {
        printf("Memory allocation failed.\n");
        return EXIT_FAILURE;
    }

    if (!readInputValues(inputValues, numberOfElements))
    {
        printf("Invalid input values.\n");

        free(inputValues);

        return EXIT_FAILURE;
    }

    SharedBuffer sharedBuffer;

    if (!initializeBuffer(&sharedBuffer, bufferCapacity))
    {
        printf("Buffer initialization failed.\n");

        free(inputValues);

        return EXIT_FAILURE;
    }

    pthread_t producerThreads[MAX_THREADS];
    pthread_t consumerThreads[MAX_THREADS];

    ProducerArgument producerArguments[MAX_THREADS];

    assignProducerArguments(
        producerArguments,
        &sharedBuffer,
        inputValues,
        numberOfElements,
        numberOfProducers
    );

    int consumerCount = createConsumerThreads(
        consumerThreads,
        numberOfConsumers,
        &sharedBuffer
    );

    int producerCount = 0;

    if (consumerCount == numberOfConsumers)
    {
        producerCount = createProducerThreads(
            producerThreads,
            producerArguments,
            numberOfProducers
        );
    }

    joinProducerThreads(producerThreads, producerCount);

    finishProduction(&sharedBuffer);

    joinConsumerThreads(consumerThreads, consumerCount);

    bool success =
        producerCount == numberOfProducers &&
        consumerCount == numberOfConsumers;

    if (success)
    {
        displayResults(&sharedBuffer);
    }
    else
    {
        printf("Execution incomplete.\n");
    }

    destroyBuffer(&sharedBuffer);

    free(inputValues);

    return success ? EXIT_SUCCESS : EXIT_FAILURE;
}
