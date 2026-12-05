#include "bst.h"

#include <stdlib.h>
#include <string.h>

struct BstNode {
    Contact contact;
    struct BstNode *left;
    struct BstNode *right;
};

typedef enum {
    CONTACT_VALUE_PHONE,
    CONTACT_VALUE_EMAIL
} ContactValueField;

static size_t bounded_name_length(const char *name)
{
    size_t length = 0;

    while (length < CONTACT_NAME_CAPACITY && name[length] != '\0') {
        length++;
    }

    return length;
}

static int has_duplicate_phone(const BstNode *root, const char *phone)
{
    if (root == NULL) {
        return 0;
    }
    if (strcmp(root->contact.phone, phone) == 0) {
        return 1;
    }

    return has_duplicate_phone(root->left, phone) ||
           has_duplicate_phone(root->right, phone);
}

static int has_duplicate_value(
    const BstNode *root,
    const Contact *contact,
    const char *excluded_name,
    ContactValueField field
)
{
    const char *candidate_value;
    const char *existing_value;

    if (root == NULL) {
        return 0;
    }

    if (excluded_name == NULL ||
        contact_name_compare(root->contact.name, excluded_name) != 0) {
        candidate_value = field == CONTACT_VALUE_PHONE ?
            contact->phone : contact->email;
        existing_value = field == CONTACT_VALUE_PHONE ?
            root->contact.phone : root->contact.email;
        if ((field == CONTACT_VALUE_PHONE &&
             strcmp(candidate_value, existing_value) == 0) ||
            (field == CONTACT_VALUE_EMAIL &&
             contact_email_compare(candidate_value, existing_value) == 0)) {
            return 1;
        }
    }

    return has_duplicate_value(root->left, contact, excluded_name, field) ||
           has_duplicate_value(root->right, contact, excluded_name, field);
}

static BstStatus insert_contact(
    BstNode **root,
    const Contact *contact,
    int enforce_value_uniqueness
)
{
    BstNode **current;
    BstNode *new_node;

    if (root == NULL || !contact_is_valid(contact)) {
        return BST_STATUS_INVALID;
    }

    if (bst_search(*root, contact->name) != NULL) {
        return BST_STATUS_DUPLICATE;
    }
    if (enforce_value_uniqueness) {
        int duplicate_phone = has_duplicate_phone(*root, contact->phone);
        int duplicate_email = has_duplicate_value(
            *root,
            contact,
            NULL,
            CONTACT_VALUE_EMAIL
        );

        if (duplicate_phone && duplicate_email) {
            return BST_STATUS_DUPLICATE_PHONE_AND_EMAIL;
        }
        if (duplicate_phone) {
            return BST_STATUS_DUPLICATE_PHONE;
        }
        if (duplicate_email) {
            return BST_STATUS_DUPLICATE_EMAIL;
        }
    }

    current = root;
    while (*current != NULL) {
        int comparison = contact_name_compare(contact->name, (*current)->contact.name);

        if (comparison == 0) {
            return BST_STATUS_DUPLICATE;
        }
        current = comparison < 0 ? &(*current)->left : &(*current)->right;
    }

    new_node = malloc(sizeof(*new_node));
    if (new_node == NULL) {
        return BST_STATUS_OUT_OF_MEMORY;
    }

    new_node->contact = *contact;
    new_node->left = NULL;
    new_node->right = NULL;
    *current = new_node;
    return BST_STATUS_OK;
}

BstStatus bst_insert(BstNode **root, const Contact *contact)
{
    return insert_contact(root, contact, 1);
}

BstStatus bst_insert_restored(BstNode **root, const Contact *contact)
{
    return insert_contact(root, contact, 0);
}

const Contact *bst_search(const BstNode *root, const char *name)
{
    size_t name_length;
    int comparison;

    if (name == NULL) {
        return NULL;
    }

    name_length = bounded_name_length(name);
    if (name_length == 0 || name_length >= CONTACT_NAME_CAPACITY) {
        return NULL;
    }

    while (root != NULL) {
        comparison = contact_name_compare(name, root->contact.name);
        if (comparison == 0) {
            return &root->contact;
        }
        root = comparison < 0 ? root->left : root->right;
    }

    return NULL;
}

static BstNode *delete_node(BstNode *root, const char *name, int *deleted)
{
    BstNode *replacement;
    BstNode *successor;

    if (root == NULL) {
        return NULL;
    }

    if (contact_name_compare(name, root->contact.name) < 0) {
        root->left = delete_node(root->left, name, deleted);
        return root;
    }
    if (contact_name_compare(name, root->contact.name) > 0) {
        root->right = delete_node(root->right, name, deleted);
        return root;
    }

    *deleted = 1;

    if (root->left == NULL) {
        replacement = root->right;
        free(root);
        return replacement;
    }
    if (root->right == NULL) {
        replacement = root->left;
        free(root);
        return replacement;
    }

    successor = root->right;
    while (successor->left != NULL) {
        successor = successor->left;
    }

    root->contact = successor->contact;
    root->right = delete_node(root->right, successor->contact.name, deleted);
    return root;
}

BstStatus bst_delete(BstNode **root, const char *name)
{
    int deleted = 0;
    size_t name_length;

    if (root == NULL || name == NULL) {
        return BST_STATUS_INVALID;
    }

    name_length = bounded_name_length(name);
    if (name_length == 0 || name_length >= CONTACT_NAME_CAPACITY) {
        return BST_STATUS_INVALID;
    }

    *root = delete_node(*root, name, &deleted);
    return deleted ? BST_STATUS_OK : BST_STATUS_NOT_FOUND;
}

static BstNode **find_node_link(BstNode **root, const char *name)
{
    BstNode **current = root;
    int comparison;

    while (*current != NULL) {
        comparison = contact_name_compare(name, (*current)->contact.name);
        if (comparison == 0) {
            return current;
        }
        current = comparison < 0 ? &(*current)->left : &(*current)->right;
    }

    return current;
}

static void insert_existing_node(BstNode **root, BstNode *node)
{
    BstNode **current = root;

    while (*current != NULL) {
        current = contact_name_compare(
            node->contact.name,
            (*current)->contact.name
        ) < 0 ?
            &(*current)->left : &(*current)->right;
    }

    *current = node;
}

BstStatus bst_update(
    BstNode **root,
    const char *old_name,
    const Contact *updated_contact
)
{
    BstNode **node_link;
    BstNode *node;
    BstNode *successor;
    BstNode **successor_link;
    size_t old_name_length;
    int duplicate_phone;
    int duplicate_email;

    if (root == NULL || old_name == NULL ||
        !contact_is_valid(updated_contact)) {
        return BST_STATUS_INVALID;
    }

    old_name_length = bounded_name_length(old_name);
    if (old_name_length == 0 || old_name_length >= CONTACT_NAME_CAPACITY) {
        return BST_STATUS_INVALID;
    }

    node_link = find_node_link(root, old_name);
    if (*node_link == NULL) {
        return BST_STATUS_NOT_FOUND;
    }
    if (contact_name_compare(old_name, updated_contact->name) != 0 &&
        bst_search(*root, updated_contact->name) != NULL) {
        return BST_STATUS_DUPLICATE;
    }
    duplicate_phone = has_duplicate_value(
        *root,
        updated_contact,
        old_name,
        CONTACT_VALUE_PHONE
    );
    duplicate_email = has_duplicate_value(
        *root,
        updated_contact,
        old_name,
        CONTACT_VALUE_EMAIL
    );
    if (duplicate_phone && duplicate_email) {
        return BST_STATUS_DUPLICATE_PHONE_AND_EMAIL;
    }
    if (duplicate_phone) {
        return BST_STATUS_DUPLICATE_PHONE;
    }
    if (duplicate_email) {
        return BST_STATUS_DUPLICATE_EMAIL;
    }

    node = *node_link;
    if (contact_name_compare(old_name, updated_contact->name) == 0) {
        node->contact = *updated_contact;
        return BST_STATUS_OK;
    }

    if (node->left == NULL) {
        *node_link = node->right;
    } else if (node->right == NULL) {
        *node_link = node->left;
    } else {
        successor_link = &node->right;
        while ((*successor_link)->left != NULL) {
            successor_link = &(*successor_link)->left;
        }

        successor = *successor_link;
        *successor_link = successor->right;
        successor->left = node->left;
        successor->right = node->right;
        *node_link = successor;
    }

    node->left = NULL;
    node->right = NULL;
    node->contact = *updated_contact;
    insert_existing_node(root, node);
    return BST_STATUS_OK;
}

void bst_inorder_traverse(
    const BstNode *root,
    BstVisitFunction visit,
    void *context
)
{
    if (root == NULL || visit == NULL) {
        return;
    }

    bst_inorder_traverse(root->left, visit, context);
    visit(&root->contact, context);
    bst_inorder_traverse(root->right, visit, context);
}

typedef struct {
    FILE *output;
    int failed;
} PrintContext;

static void print_contact(const Contact *contact, void *context)
{
    PrintContext *print_context = context;

    if (!print_context->failed &&
        fprintf(
            print_context->output,
            "Name: %s | Phone: %s | Email: %s\n",
            contact->name,
            contact->phone,
            contact->email
        ) < 0) {
        print_context->failed = 1;
    }
}

int bst_print_inorder(const BstNode *root, FILE *output)
{
    PrintContext context;

    if (output == NULL) {
        return -1;
    }

    context.output = output;
    context.failed = 0;
    bst_inorder_traverse(root, print_contact, &context);
    return context.failed || ferror(output) ? -1 : 0;
}

size_t bst_count(const BstNode *root)
{
    if (root == NULL) {
        return 0;
    }

    return 1 + bst_count(root->left) + bst_count(root->right);
}

void bst_destroy(BstNode *root)
{
    if (root == NULL) {
        return;
    }

    bst_destroy(root->left);
    bst_destroy(root->right);
    free(root);
}