
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <errno.h>
#include <limits.h>

#define MIN_CAPACITY 1
#define MAX_CAPACITY 1000
#define BUCKET_COUNT 2003
#define MAX_DATA_LENGTH 256
#define MAX_LINE_LENGTH 512
#define WHITESPACE " \t\r\n"

typedef struct QueueNode {
    int key;
    char data[MAX_DATA_LENGTH];

    struct QueueNode* previous;
    struct QueueNode* next;
} QueueNode;

typedef struct HashEntry {
    int key;
    QueueNode* node;

    struct HashEntry* next;
} HashEntry;

typedef struct LruCache {
    int capacity;
    int size;

    QueueNode* head;
    QueueNode* tail;

    HashEntry* buckets[BUCKET_COUNT];
} LruCache;

unsigned int getBucketIndex(int key) {
    return (unsigned int)key % BUCKET_COUNT;
}


HashEntry* hashMapFind(LruCache* cache, int key) {
    unsigned int index = getBucketIndex(key);

    HashEntry* current = cache->buckets[index];

    while (current != NULL) {
        if (current->key == key) {
            return current;
        }

        current = current->next;
    }

    return NULL;
}


bool hashMapInsert(LruCache* cache, int key, QueueNode* node) {
    unsigned int index = getBucketIndex(key);

    HashEntry* newEntry = malloc(sizeof(HashEntry));

    if (newEntry == NULL) {
        return false;
    }

    newEntry->key = key;
    newEntry->node = node;

    newEntry->next = cache->buckets[index];
    cache->buckets[index] = newEntry;

    return true;
}


void hashMapRemove(LruCache* cache, int key) {
    unsigned int index = getBucketIndex(key);

    HashEntry* current = cache->buckets[index];
    HashEntry* previous = NULL;

    while (current != NULL) {
        if (current->key == key) {
            if (previous == NULL) {
                cache->buckets[index] = current->next;
            } else {
                previous->next = current->next;
            }

            free(current);
            return;
        }

        previous = current;
        current = current->next;
    }
}

void detachNode(QueueNode* node) {
    node->previous->next = node->next;
    node->next->previous = node->previous;
}


void attachToFront(LruCache* cache, QueueNode* node) {
    node->next = cache->head->next;
    node->previous = cache->head;

    cache->head->next->previous = node;
    cache->head->next = node;
}

LruCache* createCache(int capacity) {
    if (capacity < MIN_CAPACITY || capacity > MAX_CAPACITY) {
        return NULL;
    }

    LruCache* cache = calloc(1, sizeof(LruCache));

    if (cache == NULL) {
        return NULL;
    }

    cache->capacity = capacity;
    cache->size = 0;

    cache->head = malloc(sizeof(QueueNode));
    cache->tail = malloc(sizeof(QueueNode));

    if (cache->head == NULL || cache->tail == NULL) {
        free(cache->head);
        free(cache->tail);
        free(cache);
        return NULL;
    }

    cache->head->previous = NULL;
    cache->head->next = cache->tail;

    cache->tail->previous = cache->head;
    cache->tail->next = NULL;

    return cache;
}


void destroyCache(LruCache* cache) {
    if (cache == NULL) {
        return;
    }

    QueueNode* current = cache->head->next;

    while (current != cache->tail) {
        QueueNode* nextNode = current->next;
        free(current);
        current = nextNode;
    }

    for (int bucket = 0; bucket < BUCKET_COUNT; bucket++) {
        HashEntry* entry = cache->buckets[bucket];

        while (entry != NULL) {
            HashEntry* nextEntry = entry->next;
            free(entry);
            entry = nextEntry;
        }
    }

    free(cache->head);
    free(cache->tail);
    free(cache);
}


const char* get(LruCache* cache, int key) {
    HashEntry* entry = hashMapFind(cache, key);

    if (entry == NULL) {
        return NULL;
    }

    QueueNode* node = entry->node;
    detachNode(node);
    attachToFront(cache, node);

    return node->data;
}


bool put(LruCache* cache, int key, const char* data) {
    if (data == NULL || strlen(data) >= MAX_DATA_LENGTH) {
        return false;
    }

    HashEntry* existingEntry = hashMapFind(cache, key);

    if (existingEntry != NULL) {
        QueueNode* node = existingEntry->node;

        strcpy(node->data, data);

        detachNode(node);
        attachToFront(cache, node);

        return true;
    }

    QueueNode* newNode = malloc(sizeof(QueueNode));

    if (newNode == NULL) {
        return false;
    }

    newNode->key = key;
    strcpy(newNode->data, data);

    if (!hashMapInsert(cache, key, newNode)) {
        free(newNode);
        return false;
    }

    attachToFront(cache, newNode);
    cache->size++;

    if (cache->size > cache->capacity) {
        QueueNode* leastRecentlyUsed = cache->tail->previous;

        detachNode(leastRecentlyUsed);

        hashMapRemove(cache, leastRecentlyUsed->key);

        free(leastRecentlyUsed);
        cache->size--;
    }

    return true;
}

bool parseInteger(const char* text, int* result) {
    if (text == NULL || *text == '\0') {
        return false;
    }

    errno = 0;

    char* endPointer;
    long value = strtol(text, &endPointer, 10);

    if (errno != 0 ||
        endPointer == text ||
        *endPointer != '\0' ||
        value < INT_MIN ||
        value > INT_MAX) {
        return false;
    }

    *result = (int)value;
    return true;
}


char* trim(char* text) {
    if (text == NULL) {
        return NULL;
    }

    while (*text != '\0' && strchr(WHITESPACE, *text) != NULL) {
        text++;
    }

    size_t length = strlen(text);

    while (length > 0 &&
           strchr(WHITESPACE, text[length - 1]) != NULL) {
        text[--length] = '\0';
    }

    return text;
}

void printWelcomeMessage(void) {
    printf("\n");
    printf("====================================\n");
    printf("          LRU CACHE SYSTEM\n");
    printf("====================================\n");
    printf("Available Commands:\n");
    printf("  createCache <capacity>\n");
    printf("  put <key> <data>\n");
    printf("  get <key>\n");
    printf("  exit\n\n");
}


void handleCreateCache(LruCache** cache, char* capacityText) {
    if (*cache != NULL) {
        printf("Error: Cache has already been created.\n");
        return;
    }

    int capacity;

    if (!parseInteger(capacityText, &capacity)) {
        printf("Error: Invalid capacity.\n");
        return;
    }

    LruCache* newCache = createCache(capacity);

    if (newCache == NULL) {
        printf("Error: Capacity must be between 1 and 1000, or memory allocation failed.\n");
        return;
    }

    *cache = newCache;

    printf("Cache created successfully with capacity %d.\n", capacity);
}


void handlePut(LruCache* cache, char* arguments) {
    if (cache == NULL) {
        printf("Error: Create cache first.\n");
        return;
    }

    if (arguments == NULL) {
        printf("Error: Usage: put <key> <data>\n");
        return;
    }

    char* keyText = strtok(arguments, WHITESPACE);
    char* data = strtok(NULL, "");

    int key;

    if (!parseInteger(keyText, &key)) {
        printf("Error: Invalid key.\n");
        return;
    }

    data = trim(data);

    if (data == NULL || *data == '\0') {
        printf("Error: Data cannot be empty.\n");
        return;
    }

    if (!put(cache, key, data)) {
        printf("Error: Data too long or memory allocation failed.\n");
        return;
    }

    printf("Value inserted/updated successfully.\n");
}


void handleGet(LruCache* cache, char* keyText) {
    if (cache == NULL) {
        printf("Error: Create cache first.\n");
        return;
    }

    int key;

    if (!parseInteger(keyText, &key)) {
        printf("Error: Invalid key. Usage: get <key>\n");
        return;
    }

    const char* result = get(cache, key);

    if (result != NULL) {
        printf("%s\n", result);
    } else {
        printf("NULL\n");
    }
}

int main(void) {
    LruCache* cache = NULL;

    char line[MAX_LINE_LENGTH];

    printWelcomeMessage();

    while (true) {
        if (fgets(line, sizeof(line), stdin) == NULL) {
            break;
        }

        if (strchr(line, '\n') == NULL && !feof(stdin)) {
            int character;

            while ((character = getchar()) != '\n' && character != EOF) {
            }

            printf("Error: Input line too long.\n");
            continue;
        }

        char* command = strtok(line, WHITESPACE);

        if (command == NULL) {
            continue;
        }

        if (strcmp(command, "exit") == 0) {
            printf("Exiting LRU Cache...\n");
            break;
        }

        if (strcmp(command, "createCache") == 0) {
            char* capacityText = strtok(NULL, WHITESPACE);
            char* extraArgument = strtok(NULL, WHITESPACE);

            if (capacityText == NULL || extraArgument != NULL) {
                printf("Error: Usage: createCache <capacity>\n");
                continue;
            }

            handleCreateCache(&cache, capacityText);
        }
        else if (strcmp(command, "put") == 0) {
            char* arguments = strtok(NULL, "");

            handlePut(cache, arguments);
        }
        else if (strcmp(command, "get") == 0) {
            char* keyText = strtok(NULL, WHITESPACE);
            char* extraArgument = strtok(NULL, WHITESPACE);

            if (extraArgument != NULL) {
                printf("Error: Usage: get <key>\n");
                continue;
            }

            handleGet(cache, keyText);
        }
        else {
            printf("Error: Unknown command.\n");
        }
    }

    destroyCache(cache);

    return 0;
}
