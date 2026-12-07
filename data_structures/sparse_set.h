#ifndef SPARSE_SET_H_
#define SPARSE_SET_H_

#include <stdint.h>
#include <stddef.h>

#include <stdio.h>

struct SparseSet
{
    void* data;
    size_t valueSize; //Size of an element
    size_t dataLen; //Element count
    size_t dataArrLen; //Data buffer capacity
    size_t* logicalToPhysical;
    size_t logicalToPhysicalArrLen; //LogicalToPhysical buffer capacity
    size_t* physicalToLogical; //This buffer's capacity is exactly:
    				           //dataArrLen / valueSize (so the data buffer's element capacity) * size_t (pretty obvious)
};

//Data must be an element of size "valueSize"
void SparseSetAddElement(struct SparseSet* set, size_t id, void* data);
void SparseSetRemoveElement(struct SparseSet* set, size_t id);

void SparseSetShrinkToFit(struct SparseSet* set);

//Returns NULL if the element is not present in the set
void* SparseSetGetElement(struct SparseSet* set, size_t id);
void SparseSetCreate(struct SparseSet* set, size_t initialElementCount, size_t elementSize);
void SparseSetFree(struct SparseSet* set);
int SparseSetHasElement(struct SparseSet* set, size_t id);
//Get the number of stored elements in the set
size_t SparseSetGetElementCount(struct SparseSet* set);
//Get the singular element size in bytes
size_t SparseSetGetElementSize(struct SparseSet* set);
size_t SparseSetGetPhysicalIndexFromID(struct SparseSet* set, size_t id);
size_t SparseSetGetIDFromPhysicalIndex(struct SparseSet* set, size_t physicalIdx);
void* SparseSetGetDataBuffer(struct SparseSet* set);

bool SparseSetClone(struct SparseSet* original, struct SparseSet* new);

//Clears the set data, but not freeing the buffer.
void SparseSetClear(struct SparseSet* set);

//Serializes the passed sparseset in the specified file stream, by appending the data at the current cursor position.
void SparseSetSerialize(struct SparseSet* set, FILE* file);

//Deserialize a SparseSet stored in a file stream, into a destination SparseSet, the set must be freed after use.
void SparseSetDeserialize(FILE* file, struct SparseSet* dest);

#ifdef SPARSE_SET_IMPL

#include <string.h>
#include <stdio.h>
#ifdef EXPECT
#error EXPECT macro already defined
#endif
#include <stdlib.h>
#define EXPECT(condition, ...)\
do\
{\
    if (!condition)\
    {\
        printf("\033[31m" "ASSERTION FAILED at %s -- line %d\n", __FILE__, __LINE__);\
        __VA_OPT__(printf("Message: " "\033[39m", __VA_ARGS__);)\
        exit(1);\
    }\
} while (0)

void SparseSetCreate(struct SparseSet* set, size_t initialElementCount, size_t elementSize)
{
    EXPECT(set, "SparseSetCreate: set is NULL");
    EXPECT(elementSize, "SparseSetCreate: elementSize is 0");

    set->valueSize = elementSize;
    set->dataLen = 0;
    if (initialElementCount == 0) initialElementCount++;

    set->data = malloc(initialElementCount * elementSize);
    EXPECT(set->data, "SparseSetCreate malloc failed");
    set->dataArrLen = initialElementCount * elementSize;

    set->logicalToPhysical = malloc((initialElementCount + 1000) * sizeof(size_t)); /*Minimum floor for allocation*/
    EXPECT(set->logicalToPhysical, "SparseSetCreate malloc failed");
    set->logicalToPhysicalArrLen = (initialElementCount + 1000) * sizeof(size_t);

    set->physicalToLogical = malloc(initialElementCount * sizeof(size_t));
    EXPECT(set->physicalToLogical, "SparseSetCreate malloc failed");
}

void SparseSetFree(struct SparseSet* set)
{
    EXPECT(set, "SparseSetFree: set is NULL");

    set->valueSize = 0;
    set->dataLen = 0;
    set->logicalToPhysicalArrLen = 0;
    free(set->data); set->data = NULL;
    free(set->logicalToPhysical); set->logicalToPhysical = NULL;
    free(set->physicalToLogical); set->physicalToLogical = NULL;
}

int SparseSetHasElement(struct SparseSet* set, size_t id)
{
    EXPECT(set, "SparseSetHasElement: set is NULL");

    if (set->dataLen == 0) return 0;
    if (id >= set->logicalToPhysicalArrLen / sizeof(size_t)) return 0;

    size_t physicalID = set->logicalToPhysical[id];
    if (physicalID >= set->dataLen) return 0;

    return set->physicalToLogical[physicalID] == id;
}

void SparseSetAddElement(struct SparseSet* set, size_t id, void* val)
{
    EXPECT(set, "SparseSetAddElement: set is NULL");

    if (SparseSetHasElement(set, id)) return;

    if (set->dataLen >= set->dataArrLen / set->valueSize)
    {
        void* ptr = realloc(set->data, set->dataArrLen * 3);
        EXPECT(ptr, "SparseSetAddElement realloc failed");
        set->data = ptr;
        set->dataArrLen *= 3;

        ptr = realloc(set->physicalToLogical, (set->dataArrLen / set->valueSize) * sizeof(size_t));
        EXPECT(ptr, "SparseSetAddElement realloc failed");
        set->physicalToLogical = ptr;
    }

    if (id >= set->logicalToPhysicalArrLen / sizeof(size_t))
    {
        void* ptr = realloc(set->logicalToPhysical, sizeof(size_t) * id * 3);
        EXPECT(ptr, "SparseSetAddElement realloc failed");
        set->logicalToPhysical = ptr;
        set->logicalToPhysicalArrLen += sizeof(size_t) * id * 3;
    }

    memcpy((char*)set->data + (set->dataLen * set->valueSize), val, set->valueSize);

    set->logicalToPhysical[id] = set->dataLen;
    set->physicalToLogical[set->dataLen] = id;

    set->dataLen++;
}

void SparseSetShrinkToFit(struct SparseSet* set)
{
	EXPECT(set, "SparseSetShrinkToFit: set is NULL");

	size_t newSize;

	newSize = set->dataLen > 0 ? set->dataLen * set->valueSize : set->valueSize;
	void* ptr = realloc(set->data, newSize);
	EXPECT(ptr, "SparseSetShrinkToFit: realloc failed");
	set->data = ptr;
	set->dataArrLen = newSize;

	ptr = realloc(set->physicalToLogical, (set->dataArrLen / set->valueSize) * sizeof(size_t));
	EXPECT(ptr, "SparseSetShrinkToFit: realloc failed");
	set->physicalToLogical = ptr;

	//fitting this logicalToPhysical buffer's to the biggest ID it has seen.
	//to get this ID we need to do a reverse engineer of the original scale, which gets
	//reallocated by id * 3 * sizeof(size_t) upon resizing.
	//sizeof(size_t) * id * 3
	newSize = set->logicalToPhysicalArrLen > sizeof(size_t) * 3 ? set->logicalToPhysicalArrLen / 3 : sizeof(size_t) * 3;
	//This should get us the perfect shrank size.

	ptr = realloc(set->logicalToPhysical, newSize);
	EXPECT(ptr, "SparseSetShrinkToFit: realloc failed");
	set->logicalToPhysical = ptr;
	set->logicalToPhysicalArrLen = newSize;
}

void SparseSetRemoveElement(struct SparseSet* set, size_t id)
{
    EXPECT(set, "SparseSetRemoveElement: set is NULL");

    if (!SparseSetHasElement(set, id)) return;

    if (id >= set->logicalToPhysicalArrLen / sizeof(size_t))
    {
        printf("SparseSetRemoveElement Error: id is greater than array length\n");
        return;
    }

    if (set->dataLen == 0)
    {
        printf("SparseSetRemoveElement Error: the set has no elements\n");
        return;
    }

    memcpy((char*)set->data + set->logicalToPhysical[id] * set->valueSize, (char*)set->data + (set->dataLen - 1)  * set->valueSize, set->valueSize);

    set->logicalToPhysical[set->physicalToLogical[set->dataLen - 1]] = set->logicalToPhysical[id]; //Swap logical index

    set->physicalToLogical[set->logicalToPhysical[id]] = set->physicalToLogical[set->dataLen - 1]; //Swap back index

    set->dataLen--;
}

void* SparseSetGetElement(struct SparseSet* set, size_t id)
{
    EXPECT(set, "SparseSetGetElement: set is NULL");

    if (id >= set->logicalToPhysicalArrLen / sizeof(size_t))
    {
        printf("SparseSetGetElement Error: id is greater than array length\n");
        return NULL;
    }

    if (set->dataLen == 0)
    {
        printf("SparseSetGetElement Error: the set has no elements\n");
        return NULL;
    }

    if (set->logicalToPhysical[id] >= set->dataLen)
    {
        printf("SparseSetGetElement Error: the id is not valid\n");
        return NULL;
    }

    if (!SparseSetHasElement(set, id)) return NULL;

    return (char*)set->data + set->logicalToPhysical[id] * set->valueSize;
}

size_t SparseSetGetElementCount(struct SparseSet* set)
{
    EXPECT(set, "SparseSetGetElementCount: set is NULL");
    return set->dataLen;
}

size_t SparseSetGetElementSize(struct SparseSet* set)
{
    EXPECT(set, "SparseSetGetElementSize: set is NULL");
    size_t SparseSetGetElementSize(struct SparseSet* set);
    return set->valueSize;
}

size_t SparseSetGetPhysicalIndexFromID(struct SparseSet* set, size_t id)
{
    EXPECT(set, "SparseSetGetPhysicalIndexFromID: set is NULL");

    if (id >= set->logicalToPhysicalArrLen / sizeof(size_t))
    {
        printf("SparseSetGetPhysicalIndexFromID: id is out of bounds\n");
        return 0;
    }

    return set->logicalToPhysical[id];
}

size_t SparseSetGetIDFromPhysicalIndex(struct SparseSet* set, size_t physicalIdx)
{
    EXPECT(set, "SparseSetGetIDFromPhysicalIndex: set is NULL");
    if (physicalIdx >= set->dataLen)
    {
        printf("SparseSetGetIDFromPhysicalIndex: physicalIdx is out of bounds\n");
        return 0;
    }

    return set->physicalToLogical[physicalIdx];
}

void* SparseSetGetDataBuffer(struct SparseSet* set)
{
    EXPECT(set, "SparseSetGetDataBuffer: set is NULL");
    return set->data;
}

bool SparseSetClone(struct SparseSet* original, struct SparseSet* new)
{
    EXPECT(original, "SparseSetClone: original is NULL");
    EXPECT(new, "SparseSetClone: new is NULL");

    if (!original->data || !original->logicalToPhysical || !original->physicalToLogical) {
        printf("SparseSetClone ERROR: original buffer is not allocated.\n");
        return false;
    }

    if (original->dataArrLen == 0 || original->logicalToPhysicalArrLen == 0) {
        printf("SparseSetClone ERROR: original buffer is empty.\n");
        return false;
    }

    if (original->valueSize == 0) {
        printf("SparseSetClone ERROR: original valueSize is 0.\n");
        return false;
    }

    new->data = malloc(original->dataArrLen);
    EXPECT(new->data, "SparseSetClone: calloc failed");
    memcpy(new->data, original->data, original->dataArrLen);

    new->valueSize = original->valueSize;
    new->dataLen = original->dataLen;
    new->dataArrLen = original->dataArrLen;

    new->logicalToPhysical = malloc(original->logicalToPhysicalArrLen);
    EXPECT(new->logicalToPhysical, "SparseSetClone: calloc failed");
    memcpy(new->logicalToPhysical, original->logicalToPhysical, original->logicalToPhysicalArrLen);

    new->logicalToPhysicalArrLen = original->logicalToPhysicalArrLen;

    new->physicalToLogical = malloc((original->dataArrLen / original->valueSize) * sizeof(size_t));
    EXPECT(new->physicalToLogical, "SparseSetClone: calloc failed");
    memcpy(new->physicalToLogical, original->physicalToLogical, (original->dataArrLen / original->valueSize) * sizeof(size_t));

    return true;
}

void SparseSetSerialize(struct SparseSet* set, FILE* file)
{
    if (!set) {
        printf("SparseSetSerialize ERROR: set is NULL.\n");
        return;
    }

    if (!file) {
        printf("SparseSetSerialize ERROR: file is NULL.\n");
        return;
    }

    if (!set->data) {
        printf("SparseSetSerialize ERROR: set.data is NULL.\n");
        return;
    }

    if (!set->logicalToPhysical) {
        printf("SparseSetSerialize ERROR: set.logicalToPhysical is NULL.\n");
        return;
    }

    if (!set->physicalToLogical) {
        printf("SparseSetSerialize ERROR: set.physicalToLogical is NULL.\n");
        return;
    }

    struct SparseSet
    {
        size_t valueSize;
        size_t dataLen;
        size_t dataArrLen;
        size_t logicalToPhysicalArrLen;
        size_t* logicalToPhysical;
        size_t* physicalToLogical;
        void* data;
    };

    fwrite(&set->valueSize, 1, sizeof(size_t), file);
    fwrite(&set->dataLen, 1, sizeof(size_t), file);
    fwrite(&set->dataArrLen, 1, sizeof(size_t), file);
    fwrite(&set->logicalToPhysicalArrLen, 1, sizeof(size_t), file);
    fwrite(set->logicalToPhysical, 1, set->logicalToPhysicalArrLen, file);
    fwrite(set->physicalToLogical, 1, (set->dataArrLen / set->valueSize) * sizeof(size_t), file);
    fwrite(set->data, 1, set->dataArrLen, file);
}

void SparseSetDeserialize(FILE* file, struct SparseSet* dest)
{
    if (!dest) {
        printf("SparseSetDeserialize ERROR: dest is NULL.\n");
        return;
    }

    if (!file) {
        printf("SparseSetDeserialize ERROR: file is NULL.\n");
        return;
    }

    struct SparseSet
    {
        size_t valueSize;
        size_t dataLen;
        size_t dataArrLen;
        size_t logicalToPhysicalArrLen;
        size_t* logicalToPhysical;
        size_t* physicalToLogical;
        void* data;
    };

    fread(&dest->valueSize, 1, sizeof(size_t), file);
    fread(&dest->dataLen, 1, sizeof(size_t), file);
    fread(&dest->dataArrLen, 1, sizeof(size_t), file);
    fread(&dest->logicalToPhysicalArrLen, 1, sizeof(size_t), file);

    dest->logicalToPhysical = malloc(dest->logicalToPhysicalArrLen);
    if (!dest->logicalToPhysical) {
        printf("SparseSetDeserialize ERROR: malloc failed on logicalToPhysical.\n");
        return;
    }

    dest->physicalToLogical = malloc((dest->dataArrLen / dest->valueSize) * sizeof(size_t));
    if (!dest->physicalToLogical) {
        printf("SparseSetDeserialize ERROR: malloc failed on physicalToLogical.\n");

        free(dest->logicalToPhysical);
        dest->logicalToPhysical = NULL;

        return;
    }

    dest->data = malloc(dest->dataArrLen);
    if (!dest->data) {
        printf("SparseSetDeserialize ERROR: malloc failed on data.\n");

        free(dest->logicalToPhysical);
        dest->logicalToPhysical = NULL;
        free(dest->physicalToLogical);
        dest->physicalToLogical = NULL;

        return;
    }

    fread(dest->logicalToPhysical, 1, dest->logicalToPhysicalArrLen, file);
    fread(dest->physicalToLogical, 1, (dest->dataArrLen / dest->valueSize) * sizeof(size_t), file);
    fread(dest->data, 1, dest->dataArrLen, file);
}

void SparseSetClear(struct SparseSet* set)
{
    if (!set) {
        printf("SparseSetClear ERROR: set is NULL.\n");
        return;
    }

    if (!set->logicalToPhysical) {
        printf("SparseSetClear ERROR: set->logicalToPhysical is NULL.\n");
        return;
    }

    if (!set->physicalToLogical) {
        printf("SparseSetClear ERROR: set->physicalToLogical is NULL.\n");
        return;
    }

    set->dataLen = 0;
    set->logicalToPhysicalArrLen = 0;
}

#endif //SPARSE_SET_IMPL

#endif //INCLUDE GUARD
