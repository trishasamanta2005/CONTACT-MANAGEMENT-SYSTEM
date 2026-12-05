#ifndef CONTACT_H
#define CONTACT_H

#include <stddef.h>

#define CONTACT_NAME_CAPACITY 100
#define CONTACT_PHONE_CAPACITY 32
#define CONTACT_EMAIL_CAPACITY 128

typedef struct {
    char name[CONTACT_NAME_CAPACITY];
    char phone[CONTACT_PHONE_CAPACITY];
    char email[CONTACT_EMAIL_CAPACITY];
} Contact;

typedef enum {
    CONTACT_STATUS_OK = 0,
    CONTACT_STATUS_INVALID_ARGUMENT,
    CONTACT_STATUS_NAME_REQUIRED,
    CONTACT_STATUS_NAME_TOO_LONG,
    CONTACT_STATUS_PHONE_REQUIRED,
    CONTACT_STATUS_PHONE_INVALID,
    CONTACT_STATUS_EMAIL_REQUIRED,
    CONTACT_STATUS_EMAIL_INVALID
} ContactStatus;

ContactStatus contact_create(
    Contact *contact,
    const char *name,
    const char *phone,
    const char *email
);
int contact_is_valid(const Contact *contact);
int contact_name_compare(const char *left, const char *right);
int contact_email_compare(const char *left, const char *right);
const char *contact_status_message(ContactStatus status);

#endif