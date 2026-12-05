#include "storage.h"

#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

#define STORAGE_FORMAT_VERSION 1U
#define STORAGE_MAX_CONTACTS 100000U

static const unsigned char file_magic[8] = {
    'C', 'M', 'S', 'B', 'S', 'T', '1', '\0'
};

static int write_bytes(FILE *file, const void *data, size_t size)
{
    return fwrite(data, 1, size, file) == size;
}

static int read_bytes(FILE *file, void *data, size_t size)
{
    return fread(data, 1, size, file) == size;
}

static int write_u32(FILE *file, uint32_t value)
{
    unsigned char bytes[4];

    bytes[0] = (unsigned char)(value & 0xffU);
    bytes[1] = (unsigned char)((value >> 8) & 0xffU);
    bytes[2] = (unsigned char)((value >> 16) & 0xffU);
    bytes[3] = (unsigned char)((value >> 24) & 0xffU);
    return write_bytes(file, bytes, sizeof(bytes));
}

static int read_u32(FILE *file, uint32_t *value)
{
    unsigned char bytes[4];

    if (!read_bytes(file, bytes, sizeof(bytes))) {
        return 0;
    }

    *value = (uint32_t)bytes[0] |
             ((uint32_t)bytes[1] << 8) |
             ((uint32_t)bytes[2] << 16) |
             ((uint32_t)bytes[3] << 24);
    return 1;
}

static int write_contact(FILE *file, const Contact *contact)
{
    return write_bytes(file, contact->name, sizeof(contact->name)) &&
           write_bytes(file, contact->phone, sizeof(contact->phone)) &&
           write_bytes(file, contact->email, sizeof(contact->email));
}

typedef struct {
    FILE *file;
    int failed;
} SaveContext;

static void save_contact(const Contact *contact, void *context)
{
    SaveContext *save_context = context;

    if (!save_context->failed &&
        !write_contact(save_context->file, contact)) {
        save_context->failed = 1;
    }
}

StorageStatus storage_save(const char *path, const BstNode *root)
{
    FILE *file;
    size_t count;
    size_t path_length;
    char *temporary_path;
    SaveContext context;
    StorageStatus status = STORAGE_STATUS_OK;

    if (path == NULL || path[0] == '\0') {
        return STORAGE_STATUS_INVALID;
    }

    count = bst_count(root);
    if (count > STORAGE_MAX_CONTACTS) {
        return STORAGE_STATUS_INVALID;
    }

    path_length = strlen(path);
    if (path_length > SIZE_MAX - sizeof(".tmp")) {
        return STORAGE_STATUS_INVALID;
    }
    temporary_path = malloc(path_length + sizeof(".tmp"));
    if (temporary_path == NULL) {
        return STORAGE_STATUS_OUT_OF_MEMORY;
    }
    memcpy(temporary_path, path, path_length);
    memcpy(temporary_path + path_length, ".tmp", sizeof(".tmp"));

    file = fopen(temporary_path, "wb");
    if (file == NULL) {
        free(temporary_path);
        return STORAGE_STATUS_IO_ERROR;
    }

    if (!write_bytes(file, file_magic, sizeof(file_magic)) ||
        !write_u32(file, STORAGE_FORMAT_VERSION) ||
        !write_u32(file, (uint32_t)count)) {
        status = STORAGE_STATUS_IO_ERROR;
    } else {
        context.file = file;
        context.failed = 0;
        bst_inorder_traverse(root, save_contact, &context);
        if (context.failed) {
            status = STORAGE_STATUS_IO_ERROR;
        }
    }

    if (fclose(file) != 0) {
        status = STORAGE_STATUS_IO_ERROR;
    }

    if (status == STORAGE_STATUS_OK) {
#ifdef _WIN32
        if (!MoveFileExA(
                temporary_path,
                path,
                MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
            status = STORAGE_STATUS_IO_ERROR;
        }
#else
        if (rename(temporary_path, path) != 0) {
            status = STORAGE_STATUS_IO_ERROR;
        }
#endif
    }
    if (status != STORAGE_STATUS_OK) {
        remove(temporary_path);
    }
    free(temporary_path);

    return status;
}

static StorageStatus read_contact(FILE *file, Contact *contact)
{
    if (!read_bytes(file, contact->name, sizeof(contact->name)) ||
        !read_bytes(file, contact->phone, sizeof(contact->phone)) ||
        !read_bytes(file, contact->email, sizeof(contact->email))) {
        return ferror(file) ? STORAGE_STATUS_IO_ERROR : STORAGE_STATUS_CORRUPT;
    }

    return contact_is_valid(contact) ?
        STORAGE_STATUS_OK : STORAGE_STATUS_CORRUPT;
}

static StorageStatus insert_balanced(
    BstNode **root,
    const Contact *contacts,
    size_t first,
    size_t end
)
{
    size_t middle;
    BstStatus bst_status;
    StorageStatus status;

    if (first >= end) {
        return STORAGE_STATUS_OK;
    }

    middle = first + (end - first) / 2;
    bst_status = bst_insert_restored(root, &contacts[middle]);
    if (bst_status == BST_STATUS_OUT_OF_MEMORY) {
        return STORAGE_STATUS_OUT_OF_MEMORY;
    }
    if (bst_status != BST_STATUS_OK) {
        return STORAGE_STATUS_CORRUPT;
    }

    status = insert_balanced(root, contacts, first, middle);
    if (status != STORAGE_STATUS_OK) {
        return status;
    }

    return insert_balanced(root, contacts, middle + 1, end);
}

static int compare_contacts_by_name(const void *left, const void *right)
{
    const Contact *left_contact = left;
    const Contact *right_contact = right;

    return contact_name_compare(left_contact->name, right_contact->name);
}

StorageStatus storage_load(const char *path, BstNode **root)
{
    FILE *file;
    BstNode *loaded_root = NULL;
    Contact *contacts = NULL;
    unsigned char magic[sizeof(file_magic)];
    uint32_t version;
    uint32_t count;
    uint32_t index;
    int trailing_byte;
    StorageStatus status = STORAGE_STATUS_OK;

    if (path == NULL || path[0] == '\0' || root == NULL || *root != NULL) {
        return STORAGE_STATUS_INVALID;
    }

    errno = 0;
    file = fopen(path, "rb");
    if (file == NULL) {
        return errno == ENOENT ?
            STORAGE_STATUS_NOT_FOUND : STORAGE_STATUS_IO_ERROR;
    }

    if (!read_bytes(file, magic, sizeof(magic))) {
        status = ferror(file) ? STORAGE_STATUS_IO_ERROR : STORAGE_STATUS_CORRUPT;
        goto cleanup;
    }
    if (memcmp(magic, file_magic, sizeof(file_magic)) != 0) {
        status = STORAGE_STATUS_CORRUPT;
        goto cleanup;
    }
    if (!read_u32(file, &version) || !read_u32(file, &count)) {
        status = ferror(file) ? STORAGE_STATUS_IO_ERROR : STORAGE_STATUS_CORRUPT;
        goto cleanup;
    }
    if (version != STORAGE_FORMAT_VERSION) {
        status = STORAGE_STATUS_UNSUPPORTED_VERSION;
        goto cleanup;
    }
    if (count > STORAGE_MAX_CONTACTS) {
        status = STORAGE_STATUS_CORRUPT;
        goto cleanup;
    }

    if (count > 0) {
        contacts = malloc((size_t)count * sizeof(*contacts));
        if (contacts == NULL) {
            status = STORAGE_STATUS_OUT_OF_MEMORY;
            goto cleanup;
        }
    }

    for (index = 0; index < count; index++) {
        status = read_contact(file, &contacts[index]);
        if (status != STORAGE_STATUS_OK) {
            goto cleanup;
        }
    }

    trailing_byte = fgetc(file);
    if (trailing_byte != EOF) {
        status = STORAGE_STATUS_CORRUPT;
        goto cleanup;
    }
    if (ferror(file)) {
        status = STORAGE_STATUS_IO_ERROR;
        goto cleanup;
    }

    if (count > 1) {
        qsort(
            contacts,
            (size_t) count,
            sizeof(*contacts),
            compare_contacts_by_name
        );
        for (index = 1; index < count; index++) {
            if (contact_name_compare(
                    contacts[index - 1].name,
                    contacts[index].name
                ) == 0) {
                status = STORAGE_STATUS_CORRUPT;
                goto cleanup;
            }
        }
    }

    status = insert_balanced(&loaded_root, contacts, 0, (size_t)count);

cleanup:
    if (fclose(file) != 0 && status == STORAGE_STATUS_OK) {
        status = STORAGE_STATUS_IO_ERROR;
    }
    free(contacts);

    if (status == STORAGE_STATUS_OK) {
        *root = loaded_root;
    } else {
        bst_destroy(loaded_root);
    }

    return status;
}

const char *storage_status_message(StorageStatus status)
{
    switch (status) {
    case STORAGE_STATUS_OK:
        return "success";
    case STORAGE_STATUS_NOT_FOUND:
        return "storage file not found";
    case STORAGE_STATUS_INVALID:
        return "invalid storage argument or contact count";
    case STORAGE_STATUS_IO_ERROR:
        return "file input/output error";
    case STORAGE_STATUS_CORRUPT:
        return "storage file is corrupt or contains invalid contacts";
    case STORAGE_STATUS_UNSUPPORTED_VERSION:
        return "storage file version is not supported";
    case STORAGE_STATUS_OUT_OF_MEMORY:
        return "not enough memory to load contacts";
    }

    return "unknown storage error";
}