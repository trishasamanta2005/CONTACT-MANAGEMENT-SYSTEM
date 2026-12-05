#ifndef STORAGE_H
#define STORAGE_H

#include "bst.h"

#define STORAGE_DEFAULT_PATH "data/contacts.dat"

typedef enum {
    STORAGE_STATUS_OK = 0,
    STORAGE_STATUS_NOT_FOUND,
    STORAGE_STATUS_INVALID,
    STORAGE_STATUS_IO_ERROR,
    STORAGE_STATUS_CORRUPT,
    STORAGE_STATUS_UNSUPPORTED_VERSION,
    STORAGE_STATUS_OUT_OF_MEMORY
} StorageStatus;

StorageStatus storage_load(const char *path, BstNode **root);
StorageStatus storage_save(const char *path, const BstNode *root);
const char *storage_status_message(StorageStatus status);

#endif