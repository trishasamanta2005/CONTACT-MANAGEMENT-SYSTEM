#ifndef BST_H
#define BST_H

#include "contact.h"

#include <stddef.h>
#include <stdio.h>

typedef struct BstNode BstNode;
typedef void (*BstVisitFunction)(const Contact *contact, void *context);

typedef enum {
    BST_STATUS_OK = 0,
    BST_STATUS_DUPLICATE,
    BST_STATUS_NOT_FOUND,
    BST_STATUS_OUT_OF_MEMORY,
    BST_STATUS_INVALID,
    BST_STATUS_DUPLICATE_PHONE,
    BST_STATUS_DUPLICATE_EMAIL,
    BST_STATUS_DUPLICATE_PHONE_AND_EMAIL
} BstStatus;

BstStatus bst_insert(BstNode **root, const Contact *contact);
BstStatus bst_insert_restored(BstNode **root, const Contact *contact);
const Contact *bst_search(const BstNode *root, const char *name);
BstStatus bst_delete(BstNode **root, const char *name);
BstStatus bst_update(
    BstNode **root,
    const char *old_name,
    const Contact *updated_contact
);
void bst_inorder_traverse(
    const BstNode *root,
    BstVisitFunction visit,
    void *context
);
int bst_print_inorder(const BstNode *root, FILE *output);
size_t bst_count(const BstNode *root);
void bst_destroy(BstNode *root);

#endif