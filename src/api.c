#include "api.h"

#include "bst.h"
#include "contact.h"
#include "mongoose.h"
#include "storage.h"

#include <limits.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define API_MAX_REQUEST_BODY 4096U
#define API_JSON_HEADERS \
    "Content-Type: application/json; charset=utf-8\r\n" \
    "Cache-Control: no-store\r\n"

typedef struct {
    char *data;
    size_t length;
    size_t capacity;
    int failed;
} JsonBuffer;

typedef struct {
    BstNode *root;
    const char *storage_path;
    const char *frontend_directory;
    int fatal;
} ApiServer;

typedef struct {
    JsonBuffer *buffer;
    int first;
    const char *search_term;
    size_t matches;
} ContactListContext;

static volatile sig_atomic_t stop_requested;

static void handle_stop_signal(int signal_number)
{
    (void) signal_number;
    stop_requested = 1;
}

static int json_reserve(JsonBuffer *buffer, size_t additional)
{
    size_t required;
    size_t capacity;
    char *new_data;

    if (buffer->failed || additional > SIZE_MAX - buffer->length - 1) {
        buffer->failed = 1;
        return 0;
    }

    required = buffer->length + additional + 1;
    if (required <= buffer->capacity) {
        return 1;
    }

    capacity = buffer->capacity == 0 ? 128 : buffer->capacity;
    while (capacity < required) {
        if (capacity > SIZE_MAX / 2) {
            capacity = required;
            break;
        }
        capacity *= 2;
    }

    new_data = realloc(buffer->data, capacity);
    if (new_data == NULL) {
        buffer->failed = 1;
        return 0;
    }

    buffer->data = new_data;
    buffer->capacity = capacity;
    return 1;
}

static int json_append_bytes(JsonBuffer *buffer, const char *data, size_t length)
{
    if (!json_reserve(buffer, length)) {
        return 0;
    }

    memcpy(buffer->data + buffer->length, data, length);
    buffer->length += length;
    buffer->data[buffer->length] = '\0';
    return 1;
}

static int json_append_text(JsonBuffer *buffer, const char *text)
{
    return json_append_bytes(buffer, text, strlen(text));
}

static int json_append_char(JsonBuffer *buffer, char value)
{
    return json_append_bytes(buffer, &value, 1);
}

static int json_append_string(JsonBuffer *buffer, const char *text)
{
    const unsigned char *current = (const unsigned char *) text;
    static const char hex[] = "0123456789abcdef";

    if (!json_append_char(buffer, '"')) {
        return 0;
    }

    while (*current != '\0') {
        char escaped[6];

        switch (*current) {
        case '"':
            if (!json_append_text(buffer, "\\\"")) return 0;
            break;
        case '\\':
            if (!json_append_text(buffer, "\\\\")) return 0;
            break;
        case '\b':
            if (!json_append_text(buffer, "\\b")) return 0;
            break;
        case '\f':
            if (!json_append_text(buffer, "\\f")) return 0;
            break;
        case '\n':
            if (!json_append_text(buffer, "\\n")) return 0;
            break;
        case '\r':
            if (!json_append_text(buffer, "\\r")) return 0;
            break;
        case '\t':
            if (!json_append_text(buffer, "\\t")) return 0;
            break;
        default:
            if (*current < 0x20) {
                escaped[0] = '\\';
                escaped[1] = 'u';
                escaped[2] = '0';
                escaped[3] = '0';
                escaped[4] = hex[*current >> 4];
                escaped[5] = hex[*current & 0x0f];
                if (!json_append_bytes(buffer, escaped, sizeof(escaped))) {
                    return 0;
                }
            } else if (!json_append_char(buffer, (char) *current)) {
                return 0;
            }
        }
        current++;
    }

    return json_append_char(buffer, '"');
}

static int json_append_contact(JsonBuffer *buffer, const Contact *contact)
{
    return json_append_text(buffer, "{\"name\":") &&
           json_append_string(buffer, contact->name) &&
           json_append_text(buffer, ",\"phone\":") &&
           json_append_string(buffer, contact->phone) &&
           json_append_text(buffer, ",\"email\":") &&
           json_append_string(buffer, contact->email) &&
           json_append_char(buffer, '}');
}

static void json_buffer_free(JsonBuffer *buffer)
{
    free(buffer->data);
    buffer->data = NULL;
    buffer->length = 0;
    buffer->capacity = 0;
}

static void send_error(
    struct mg_connection *connection,
    int status_code,
    const char *message
)
{
    mg_http_reply(
        connection,
        status_code,
        API_JSON_HEADERS,
        "{\"error\":%m}\n",
        MG_ESC(message)
    );
}

static void send_json_buffer(
    struct mg_connection *connection,
    int status_code,
    JsonBuffer *buffer
)
{
    if (buffer->failed || buffer->length > INT_MAX) {
        send_error(connection, 500, "Could not build response");
        return;
    }

    mg_http_reply(
        connection,
        status_code,
        API_JSON_HEADERS,
        "%.*s",
        (int) buffer->length,
        buffer->data == NULL ? "" : buffer->data
    );
}

static void send_contact(
    struct mg_connection *connection,
    int status_code,
    const Contact *contact
)
{
    JsonBuffer buffer = {0};

    if (json_append_text(&buffer, "{\"contact\":") &&
        json_append_contact(&buffer, contact) &&
        json_append_char(&buffer, '}')) {
        send_json_buffer(connection, status_code, &buffer);
    } else {
        send_error(connection, 500, "Could not build response");
    }

    json_buffer_free(&buffer);
}

static unsigned char ascii_lower(unsigned char character)
{
    if (character >= 'A' && character <= 'Z') {
        return (unsigned char)(character + ('a' - 'A'));
    }

    return character;
}

static int contains_case_insensitive(const char *text, const char *query)
{
    const unsigned char *start;

    for (start = (const unsigned char *) text; *start != '\0'; start++) {
        const unsigned char *candidate = start;
        const unsigned char *term = (const unsigned char *) query;

        while (*term != '\0' && *candidate != '\0') {
            if (ascii_lower(*candidate) != ascii_lower(*term)) {
                break;
            }
            candidate++;
            term++;
        }
        if (*term == '\0') {
            return 1;
        }
    }

    return 0;
}

static void append_list_contact(const Contact *contact, void *context)
{
    ContactListContext *list_context = context;
    JsonBuffer *buffer = list_context->buffer;

    if (buffer->failed ||
        (list_context->search_term != NULL &&
         !contains_case_insensitive(contact->name, list_context->search_term))) {
        return;
    }

    if ((!list_context->first && !json_append_char(buffer, ',')) ||
        !json_append_contact(buffer, contact)) {
        buffer->failed = 1;
        return;
    }
    list_context->first = 0;
    list_context->matches++;
}

static void send_contact_list(
    struct mg_connection *connection,
    BstNode *root,
    const char *search_term
)
{
    JsonBuffer buffer = {0};
    ContactListContext context;

    context.buffer = &buffer;
    context.first = 1;
    context.search_term = search_term;
    context.matches = 0;
    if (json_append_text(&buffer, "{\"contacts\":[")) {
        bst_inorder_traverse(root, append_list_contact, &context);
    }
    if (!buffer.failed) {
        json_append_text(&buffer, "]}");
    }

    if (buffer.failed) {
        send_json_buffer(connection, 200, &buffer);
    } else if (search_term != NULL && context.matches == 0) {
        send_error(connection, 404, "Contact not found");
    } else {
        send_json_buffer(connection, 200, &buffer);
    }
    json_buffer_free(&buffer);
}

static int parse_contact(
    struct mg_connection *connection,
    const struct mg_http_message *request,
    Contact *contact
)
{
    char *name;
    char *phone;
    char *email;
    ContactStatus status;

    if (request->body.len == 0) {
        send_error(connection, 400, "A JSON contact body is required");
        return 0;
    }
    if (request->body.len > API_MAX_REQUEST_BODY) {
        send_error(connection, 413, "Request body is too large");
        return 0;
    }

    name = mg_json_get_str(request->body, "$.name");
    phone = mg_json_get_str(request->body, "$.phone");
    email = mg_json_get_str(request->body, "$.email");
    if (name == NULL || phone == NULL || email == NULL) {
        mg_free(name);
        mg_free(phone);
        mg_free(email);
        send_error(connection, 400, "Body must contain string name, phone, and email fields");
        return 0;
    }

    status = contact_create(contact, name, phone, email);
    mg_free(name);
    mg_free(phone);
    mg_free(email);

    if (status != CONTACT_STATUS_OK) {
        send_error(connection, 400, contact_status_message(status));
        return 0;
    }

    return 1;
}

static int get_query_name(
    struct mg_connection *connection,
    const struct mg_http_message *request,
    char name[CONTACT_NAME_CAPACITY]
)
{
    int length;

    if (request->query.len == 0) {
        send_error(connection, 400, "A name query parameter is required");
        return 0;
    }

    length = mg_http_get_var(
        &request->query,
        "name",
        name,
        CONTACT_NAME_CAPACITY
    );
    if (length <= 0) {
        send_error(connection, 400, "The name query parameter is missing or too long");
        return 0;
    }

    return 1;
}

static int persist_change(ApiServer *server)
{
    StorageStatus status = storage_save(server->storage_path, server->root);

    if (status == STORAGE_STATUS_OK) {
        return 1;
    }

    fprintf(stderr, "Could not save contacts: %s\n",
            storage_status_message(status));
    return 0;
}

static void send_duplicate_error(
    struct mg_connection *connection,
    BstStatus status,
    int is_update
)
{
    const char *message;

    if (status == BST_STATUS_DUPLICATE) {
        message = is_update ?
            "Another contact already uses that name, regardless of capitalization." :
            "A contact with that name already exists, regardless of capitalization.";
    } else if (status == BST_STATUS_DUPLICATE_PHONE) {
        message = "Another contact already uses that phone number.";
    } else if (status == BST_STATUS_DUPLICATE_EMAIL) {
        message = "Another contact already uses that email address.";
    } else {
        message = "Another contact already uses that phone number and email address.";
    }

    send_error(connection, 409, message);
}

static void handle_list_or_search(
    ApiServer *server,
    struct mg_connection *connection,
    struct mg_http_message *request
)
{
    char name[CONTACT_NAME_CAPACITY];

    if (request->query.len == 0) {
        send_contact_list(connection, server->root, NULL);
        return;
    }
    if (!get_query_name(connection, request, name)) {
        return;
    }

    send_contact_list(connection, server->root, name);
}

static void handle_add(
    ApiServer *server,
    struct mg_connection *connection,
    struct mg_http_message *request
)
{
    Contact contact;
    BstStatus status;

    if (!parse_contact(connection, request, &contact)) {
        return;
    }

    status = bst_insert(&server->root, &contact);
    if (status == BST_STATUS_DUPLICATE_PHONE ||
        status == BST_STATUS_DUPLICATE_PHONE_AND_EMAIL) {
        send_error(connection, 409, "This phone number already exists.");
        return;
    }
    if (status == BST_STATUS_DUPLICATE ||
        status == BST_STATUS_DUPLICATE_EMAIL) {
        send_duplicate_error(connection, status, 0);
        return;
    }
    if (status == BST_STATUS_OUT_OF_MEMORY) {
        send_error(connection, 500, "Not enough memory to add contact");
        return;
    }
    if (status != BST_STATUS_OK) {
        send_error(connection, 400, "Invalid contact");
        return;
    }

    if (!persist_change(server)) {
        if (bst_delete(&server->root, contact.name) != BST_STATUS_OK) {
            server->fatal = 1;
        }
        send_error(connection, 500, "Could not persist contact");
        return;
    }

    send_contact(connection, 201, &contact);
}

static void handle_update(
    ApiServer *server,
    struct mg_connection *connection,
    struct mg_http_message *request
)
{
    char old_name[CONTACT_NAME_CAPACITY];
    Contact old_contact;
    Contact updated_contact;
    const Contact *existing;
    BstStatus status;

    if (!get_query_name(connection, request, old_name) ||
        !parse_contact(connection, request, &updated_contact)) {
        return;
    }

    existing = bst_search(server->root, old_name);
    if (existing == NULL) {
        send_error(connection, 404, "Contact to update was not found");
        return;
    }
    old_contact = *existing;

    status = bst_update(&server->root, old_name, &updated_contact);
    if (status == BST_STATUS_DUPLICATE ||
        status == BST_STATUS_DUPLICATE_PHONE ||
        status == BST_STATUS_DUPLICATE_EMAIL ||
        status == BST_STATUS_DUPLICATE_PHONE_AND_EMAIL) {
        send_duplicate_error(connection, status, 1);
        return;
    }
    if (status == BST_STATUS_NOT_FOUND) {
        send_error(connection, 404, "Contact to update was not found");
        return;
    }
    if (status != BST_STATUS_OK) {
        send_error(connection, 400, "Invalid contact update");
        return;
    }

    if (!persist_change(server)) {
        if (bst_update(&server->root, updated_contact.name, &old_contact) !=
            BST_STATUS_OK) {
            server->fatal = 1;
        }
        send_error(connection, 500, "Could not persist contact update");
        return;
    }

    send_contact(connection, 200, &updated_contact);
}

static void handle_delete(
    ApiServer *server,
    struct mg_connection *connection,
    struct mg_http_message *request
)
{
    char name[CONTACT_NAME_CAPACITY];
    Contact deleted_contact;
    const Contact *existing;
    BstStatus status;

    if (!get_query_name(connection, request, name)) {
        return;
    }

    existing = bst_search(server->root, name);
    if (existing == NULL) {
        send_error(connection, 404, "Contact not found");
        return;
    }
    deleted_contact = *existing;

    status = bst_delete(&server->root, name);
    if (status != BST_STATUS_OK) {
        send_error(connection, 500, "Could not delete contact");
        return;
    }

    if (!persist_change(server)) {
        if (bst_insert(&server->root, &deleted_contact) != BST_STATUS_OK) {
            server->fatal = 1;
        }
        send_error(connection, 500, "Could not persist contact deletion");
        return;
    }

    mg_http_reply(
        connection,
        200,
        API_JSON_HEADERS,
        "{\"message\":%m}\n",
        MG_ESC("Contact deleted")
    );
}

static void handle_contacts(
    ApiServer *server,
    struct mg_connection *connection,
    struct mg_http_message *request
)
{
    if (mg_match(request->method, mg_str("GET"), NULL)) {
        handle_list_or_search(server, connection, request);
    } else if (mg_match(request->method, mg_str("POST"), NULL)) {
        handle_add(server, connection, request);
    } else if (mg_match(request->method, mg_str("PUT"), NULL)) {
        handle_update(server, connection, request);
    } else if (mg_match(request->method, mg_str("DELETE"), NULL)) {
        handle_delete(server, connection, request);
    } else {
        mg_http_reply(
            connection,
            405,
            "Allow: GET, POST, PUT, DELETE\r\n" API_JSON_HEADERS,
            "{\"error\":%m}\n",
            MG_ESC("Method not allowed")
        );
    }
}

static void http_event_handler(
    struct mg_connection *connection,
    int event,
    void *event_data
)
{
    ApiServer *server = connection->fn_data;

    if (event != MG_EV_HTTP_MSG) {
        return;
    }

    {
        struct mg_http_message *request = event_data;

        if (mg_match(request->uri, mg_str("/api/contacts"), NULL)) {
            handle_contacts(server, connection, request);
        } else if (mg_match(request->uri, mg_str("/api/#"), NULL)) {
            send_error(connection, 404, "API endpoint not found");
        } else {
            struct mg_http_serve_opts options = {0};
            options.root_dir = server->frontend_directory;
            options.fs = &mg_fs_posix;
            mg_http_serve_dir(connection, request, &options);
        }
    }
}

int api_server_run(
    const char *listen_url,
    const char *frontend_directory,
    const char *storage_path
)
{
    ApiServer server = {0};
    struct mg_mgr manager;
    struct mg_connection *listener;
    StorageStatus status;

    if (listen_url == NULL || frontend_directory == NULL ||
        storage_path == NULL) {
        fprintf(stderr, "Server configuration is incomplete.\n");
        return 1;
    }

    server.storage_path = storage_path;
    server.frontend_directory = frontend_directory;
    status = storage_load(storage_path, &server.root);
    if (status != STORAGE_STATUS_OK &&
        status != STORAGE_STATUS_NOT_FOUND) {
        fprintf(stderr, "Could not load contacts: %s\n",
                storage_status_message(status));
        return 1;
    }
    if (status == STORAGE_STATUS_NOT_FOUND) {
        printf("No saved contacts found. Starting with an empty contact list.\n");
    } else {
        printf("Loaded %zu contact(s).\n", bst_count(server.root));
    }

    stop_requested = 0;
    signal(SIGINT, handle_stop_signal);
    signal(SIGTERM, handle_stop_signal);

    mg_mgr_init(&manager);
    listener = mg_http_listen(&manager, listen_url, http_event_handler, &server);
    if (listener == NULL) {
        fprintf(stderr, "Could not listen on %s\n", listen_url);
        mg_mgr_free(&manager);
        bst_destroy(server.root);
        return 1;
    }

    printf("Contact Management System is listening at %s\n", listen_url);
    printf("Press Ctrl+C to stop the server.\n");

    while (!stop_requested && !server.fatal) {
        mg_mgr_poll(&manager, 100);
    }

    mg_mgr_free(&manager);
    bst_destroy(server.root);
    return server.fatal ? 1 : 0;
}