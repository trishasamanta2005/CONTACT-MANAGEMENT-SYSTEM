#include "contact.h"

#include <string.h>

static size_t bounded_length(const char *text, size_t capacity)
{
    size_t length = 0;

    while (length < capacity && text[length] != '\0') {
        length++;
    }

    return length;
}

static int has_terminator(const char *text, size_t capacity)
{
    return memchr(text, '\0', capacity) != NULL;
}

static int contains_non_whitespace(const char *text, size_t length)
{
    size_t index;

    for (index = 0; index < length; index++) {
        switch (text[index]) {
        case ' ':
        case '\t':
        case '\n':
        case '\r':
        case '\v':
        case '\f':
            break;
        default:
            return 1;
        }
    }

    return 0;
}

static int is_ascii_letter(char character)
{
    return (character >= 'A' && character <= 'Z') ||
           (character >= 'a' && character <= 'z');
}

static int is_ascii_letter_or_digit(char character)
{
    return is_ascii_letter(character) ||
           (character >= '0' && character <= '9');
}

static int is_email_valid(const char *email, size_t length)
{
    size_t at_index = length;
    size_t index;
    size_t local_length;
    size_t label_start;
    int has_domain_dot = 0;

    for (index = 0; index < length; index++) {
        if (email[index] == '@') {
            if (at_index != length) {
                return 0;
            }
            at_index = index;
        }
    }

    if (at_index == length || at_index == 0 || at_index + 1 >= length) {
        return 0;
    }

    local_length = at_index;
    if (local_length > 64 || email[0] == '.' ||
        email[local_length - 1] == '.') {
        return 0;
    }
    for (index = 0; index < local_length; index++) {
        char character = email[index];

        if (character == '.' && index > 0 && email[index - 1] == '.') {
            return 0;
        }
        if (!is_ascii_letter_or_digit(character) &&
            character != '.' && character != '_' &&
            character != '%' && character != '+' &&
            character != '-') {
            return 0;
        }
    }

    label_start = at_index + 1;
    for (index = label_start; index <= length; index++) {
        if (index == length || email[index] == '.') {
            size_t label_length = index - label_start;

            if (label_length == 0 || email[label_start] == '-' ||
                email[index - 1] == '-') {
                return 0;
            }
            if (index == length) {
                size_t label_index;
                int has_letter = 0;

                if (label_length < 2) {
                    return 0;
                }
                for (label_index = label_start; label_index < length;
                     label_index++) {
                    if (is_ascii_letter(email[label_index])) {
                        has_letter = 1;
                        break;
                    }
                }
                if (!has_letter) {
                    return 0;
                }
            }
            if (index < length) {
                has_domain_dot = 1;
            }
            label_start = index + 1;
        } else if (!is_ascii_letter_or_digit(email[index]) &&
                   email[index] != '-') {
            return 0;
        }
    }

    return has_domain_dot;
}

static ContactStatus validate_fields(
    const char *name,
    size_t name_length,
    const char *phone,
    size_t phone_length,
    const char *email,
    size_t email_length
)
{
    size_t index;

    if (name_length == 0 || !contains_non_whitespace(name, name_length)) {
        return CONTACT_STATUS_NAME_REQUIRED;
    }
    if (name_length >= CONTACT_NAME_CAPACITY) {
        return CONTACT_STATUS_NAME_TOO_LONG;
    }
    if (phone_length == 0) {
        return CONTACT_STATUS_PHONE_REQUIRED;
    }
    if (phone_length != 10) {
        return CONTACT_STATUS_PHONE_INVALID;
    }
    for (index = 0; index < phone_length; index++) {
        if (phone[index] < '0' || phone[index] > '9') {
            return CONTACT_STATUS_PHONE_INVALID;
        }
    }
    if (email_length == 0) {
        return CONTACT_STATUS_EMAIL_REQUIRED;
    }
    if (email_length >= CONTACT_EMAIL_CAPACITY ||
        !is_email_valid(email, email_length)) {
        return CONTACT_STATUS_EMAIL_INVALID;
    }

    return CONTACT_STATUS_OK;
}

ContactStatus contact_create(
    Contact *contact,
    const char *name,
    const char *phone,
    const char *email
)
{
    Contact new_contact = {{0}, {0}, {0}};
    size_t name_length;
    size_t phone_length;
    size_t email_length;
    ContactStatus status;

    if (contact == NULL || name == NULL || phone == NULL || email == NULL) {
        return CONTACT_STATUS_INVALID_ARGUMENT;
    }

    name_length = bounded_length(name, sizeof(new_contact.name));
    phone_length = bounded_length(phone, sizeof(new_contact.phone));
    email_length = bounded_length(email, sizeof(new_contact.email));

    status = validate_fields(
        name,
        name_length,
        phone,
        phone_length,
        email,
        email_length
    );
    if (status != CONTACT_STATUS_OK) {
        return status;
    }

    memcpy(new_contact.name, name, name_length + 1);
    memcpy(new_contact.phone, phone, phone_length + 1);
    memcpy(new_contact.email, email, email_length + 1);
    *contact = new_contact;

    return CONTACT_STATUS_OK;
}

int contact_is_valid(const Contact *contact)
{
    if (contact == NULL ||
        !has_terminator(contact->name, sizeof(contact->name)) ||
        !has_terminator(contact->phone, sizeof(contact->phone)) ||
        !has_terminator(contact->email, sizeof(contact->email))) {
        return 0;
    }

    return validate_fields(
        contact->name,
        bounded_length(contact->name, sizeof(contact->name)),
        contact->phone,
        bounded_length(contact->phone, sizeof(contact->phone)),
        contact->email,
        bounded_length(contact->email, sizeof(contact->email))
    ) == CONTACT_STATUS_OK;
}

static int ascii_case_compare(const char *left, const char *right)
{
    unsigned char left_character;
    unsigned char right_character;

    if (left == NULL || right == NULL) {
        return left == right ? 0 : (left == NULL ? -1 : 1);
    }

    do {
        left_character = (unsigned char) *left++;
        right_character = (unsigned char) *right++;

        if (left_character >= 'A' && left_character <= 'Z') {
            left_character = (unsigned char)(left_character + ('a' - 'A'));
        }
        if (right_character >= 'A' && right_character <= 'Z') {
            right_character = (unsigned char)(right_character + ('a' - 'A'));
        }
        if (left_character != right_character) {
            return left_character < right_character ? -1 : 1;
        }
    } while (left_character != '\0');

    return 0;
}

int contact_name_compare(const char *left, const char *right)
{
    return ascii_case_compare(left, right);
}

int contact_email_compare(const char *left, const char *right)
{
    return ascii_case_compare(left, right);
}

const char *contact_status_message(ContactStatus status)
{
    switch (status) {
    case CONTACT_STATUS_OK:
        return "Contact details are valid.";
    case CONTACT_STATUS_INVALID_ARGUMENT:
        return "Contact details could not be read.";
    case CONTACT_STATUS_NAME_REQUIRED:
        return "Enter a contact name.";
    case CONTACT_STATUS_NAME_TOO_LONG:
        return "Name must be 99 characters or fewer.";
    case CONTACT_STATUS_PHONE_REQUIRED:
        return "Enter a phone number.";
    case CONTACT_STATUS_PHONE_INVALID:
        return "Phone number must contain exactly 10 digits.";
    case CONTACT_STATUS_EMAIL_REQUIRED:
        return "Enter an email address.";
    case CONTACT_STATUS_EMAIL_INVALID:
        return "Enter a valid email address, such as name@example.com.";
    }

    return "Contact details are invalid.";
}