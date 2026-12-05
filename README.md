# Contact Management System Using Binary Search Tree (BST)

A lightweight, full-stack contact management web application powered by a C11 backend, an in-memory **Binary Search Tree (BST)**, an embedded **Mongoose** HTTP server, persistent **binary `.dat` storage**, and a responsive **HTML5 / CSS3 / Vanilla JavaScript** frontend.

---

## 1. Project Overview

The **Contact Management System Using Binary Search Tree (BST)** provides a clean, browser-based interface for storing, browsing, searching, editing, and deleting contacts while keeping all core data structures, validation, and file persistence implemented in C.

### Why a Binary Search Tree (BST) Is Used
- **Natural Alphabetical Ordering:** Contacts are keyed by case-insensitive contact name (`contact_name_compare`). Performing an in-order traversal (`left -> node -> right`) automatically yields all contacts in alphabetical order without re-sorting the dataset on every request.
- **Structured Lookup, Insertion, and Deletion:** Exact-key operations (checking duplicate names, finding a contact to update or delete, and inserting new nodes) navigate directly down the tree based on lexicographical comparison.
- **Balanced Startup Restoration:** When loading saved contacts from disk at startup, the backend sorts the records and inserts them recursively by midpoint (`insert_balanced`) so the initial in-memory BST starts balanced.

---

## 2. Problem Statement

Managing a growing contact directory manually or with unsorted flat lists makes it difficult to:
1. Keep contacts consistently ordered alphabetically as records are added, renamed, or deleted.
2. Enforce strict data integrity rules (such as preventing duplicate names, duplicate phone numbers, or malformed email addresses) across all operations.
3. Persist structured contact records reliably across application restarts without corrupting stored data during writes.

This project addresses these challenges by combining a BST-backed C backend with a responsive web interface and an atomic-replace binary persistence layer.

---

## 3. Project Objectives

- Implement contact **Create, Read, Search, Update, and Delete (CRUD)** operations in C using a Binary Search Tree.
- Maintain alphabetical contact listing automatically through BST in-order traversal.
- Support partial, case-insensitive contact name searching via the HTTP API and web UI.
- Validate all contact fields (`name`, `phone`, `email`) and enforce uniqueness rules on both the client and C server.
- Persist contacts safely across restarts in a versioned binary `.dat` file.
- Provide a responsive, accessible web interface with persistent Light and Dark themes served directly by the C executable.

---

## 4. Technology Stack

| Layer | Technology | Role in Project |
| --- | --- | --- |
| **Frontend** | HTML5, CSS3, Vanilla JavaScript | Semantic UI (`index.html`), responsive styling and Light/Dark themes (`styles.css`), client-side validation and `fetch()` API communication (`app.js`). |
| **Backend** | C (C11) | Core application logic, input validation, JSON serialization, BST operations, and binary storage management. |
| **Data Structure** | Binary Search Tree (BST) | Stores `Contact` records in memory keyed by case-insensitive name (`src/bst.c`, `src/bst.h`). |
| **HTTP Server** | Mongoose 7.24 | Embedded C HTTP server (`src/mongoose.c`, `src/mongoose.h`) serving static frontend files and JSON API endpoints on `127.0.0.1:8000`. |
| **Data Storage** | Binary `.dat` File | Versioned binary persistence (`data/contacts.dat` via `src/storage.c`) storing fixed-size `Contact` structs. |
| **Compiler** | GCC (MSYS2 UCRT64 on Windows) | Compiles C11 sources with `-Wall -Wextra -Wpedantic` and links WinSock2 (`-lws2_32`). |
| **Development Environment** | Visual Studio Code / Antigravity | Source editing, building, and local/tunnel launch scripting. |

---

## 5. System Architecture

The application runs as a single native C executable (`contact_manager.exe`). On startup, `main()` invokes `api_server_run()` (`src/api.c`), which loads contacts from `data/contacts.dat` into a balanced BST and starts Mongoose's non-blocking event loop (`mg_mgr_poll`) bound to `http://127.0.0.1:8000`.

```mermaid
flowchart TD
    Browser["Web Browser (frontend/index.html, app.js, styles.css)"]
    HTTP["Mongoose Embedded HTTP Server (127.0.0.1:8000)"]
    Static["Static File Serving (frontend/)"]
    API["JSON REST API (/api/contacts in src/api.c)"]
    Validation["Contact Validation & Comparison (src/contact.c)"]
    BST["In-Memory Binary Search Tree (src/bst.c)"]
    Storage["Binary Persistence (src/storage.c)"]
    Disk["Binary File (data/contacts.dat)"]

    Browser -->|"GET / (HTML, CSS, JS)"| HTTP
    Browser -->|"GET, POST, PUT, DELETE /api/contacts (JSON)"| HTTP
    HTTP --> Static
    HTTP --> API
    API --> Validation
    API --> BST
    API -->|"storage_save() on add/update/delete"| Storage
    Storage -->|"fopen / fwrite / MoveFileExA"| Disk
    Disk -->|"storage_load() on startup"| Storage
    Storage -->|"insert_balanced()"| BST
```

### Request and Data Flow
1. **Startup:** `api_server_run()` calls `storage_load("data/contacts.dat", &server.root)` to restore saved contacts into a balanced BST, then binds Mongoose to `http://127.0.0.1:8000`.
2. **Initial Page Load:** The browser requests `/`, receiving `frontend/index.html`, `styles.css`, and `app.js`. On load, `app.js` calls `GET /api/contacts`.
3. **Listing & Searching:** `src/api.c` traverses the BST in-order (`bst_inorder_traverse`) and streams matching contacts as JSON (`{"contacts":[...]}`), preserving alphabetical order.
4. **Mutations (`POST`, `PUT`, `DELETE`):**
   - `src/api.c` parses JSON fields (`mg_json_get_str`) or query parameters (`mg_http_get_var`) and validates input via `contact_create()`.
   - The in-memory BST is updated (`bst_insert`, `bst_update`, or `bst_delete`).
   - `persist_change()` calls `storage_save()` to write the updated tree to `data/contacts.dat.tmp` and atomically replace `data/contacts.dat`. If disk persistence fails, the in-memory BST change is rolled back before returning an HTTP `500` error.

### HTTP API Endpoints

| Method | Endpoint | Purpose | Status Codes |
| --- | --- | --- | --- |
| `GET` | `/api/contacts` | List all contacts in alphabetical order | `200` |
| `GET` | `/api/contacts?name=<query>` | Partial, case-insensitive search by name (alphabetical results) | `200`, `400`, `404` |
| `POST` | `/api/contacts` | Add a new contact (`{"name","phone","email"}`) | `201`, `400`, `409`, `413`, `500` |
| `PUT` | `/api/contacts?name=<old_name>` | Update or rename an existing contact | `200`, `400`, `404`, `409`, `500` |
| `DELETE` | `/api/contacts?name=<name>` | Delete a contact by exact case-insensitive name | `200`, `400`, `404`, `500` |

---

## 6. Core Data Structure

The BST is defined in [src/bst.c](src/bst.c) and [src/bst.h](src/bst.h). Each node (`struct BstNode`) stores a `Contact` struct (`name[100]`, `phone[32]`, `email[128]`) alongside `left` and `right` child pointers.

### Key Operations
- **Comparison Key:** All tree ordering uses `contact_name_compare(left, right)` in [src/contact.c](src/contact.c), which performs ASCII case-insensitive lexicographical comparison (`A–Z` folded to `a–z`).
- **Insertion (`bst_insert`):**
  1. Validates the contact (`contact_is_valid`).
  2. Rejects duplicate names via `bst_search`, duplicate phone numbers via `has_duplicate_phone`, and duplicate case-insensitive emails via `has_duplicate_value`.
  3. Walks from the root (`comparison < 0` goes `left`, `> 0` goes `right`) and allocates a new leaf node.
  *(On startup, `bst_insert_restored` skips phone/email uniqueness checks so older saved `.dat` files still load cleanly.)*
- **Searching (Two Verified Mechanisms):**
  1. **Exact Key Search (`bst_search`):** Traverses left/right using `contact_name_compare` to locate an exact case-insensitive name match. Used internally for duplicate checks, `PUT` updates, and `DELETE` lookups.
  2. **Partial, Case-Insensitive API Search (`GET /api/contacts?name=...`):** Traverses the BST in-order (`bst_inorder_traverse`) and filters each contact with `contains_case_insensitive(contact->name, query)` in [src/api.c](src/api.c), returning every contact whose name contains the search substring regardless of capitalization.
- **Deletion (`bst_delete` / `delete_node`):**
  - **0 or 1 child:** Replaces the node with its non-null child (or `NULL`) and frees it.
  - **2 children:** Finds the **in-order successor** (leftmost node in `root->right`), copies the successor's `Contact` data into the node, and recursively deletes the successor node.
- **Updating (`bst_update`):**
  - Verifies the target contact exists and checks that any changed name, phone, or email does not conflict with *other* contacts (excluding `old_name`, so an edited contact can keep its own phone and email).
  - If the name key is unchanged, updates `node->contact` in place.
  - If renamed, unlinks the node from its current BST position (re-linking via its in-order successor when it has two children) and re-inserts it at its new sorted position (`insert_existing_node`).
- **Alphabetical Ordering (`bst_inorder_traverse`):**
  - Recursively visits `root->left`, invokes the `visit` callback on `&root->contact`, and visits `root->right`. Because left subtrees contain smaller keys and right subtrees contain larger keys, in-order traversal always produces A–Z sorted output.

---

## 7. Features Implemented

- **Add Contacts:** Create contacts with full name, 10-digit phone number, and email address.
- **Edit Contacts:** Load any existing contact into the form, edit fields or rename the contact (automatically repositioning it in the BST), or cancel editing.
- **Delete Contacts:** Remove contacts with a confirmation prompt before issuing `DELETE`.
- **Partial & Case-Insensitive Search:** Filter contacts by any substring of a name regardless of capitalization, with a **Clear** button to return to the full directory.
- **Duplicate Phone & Email Validation:** Prevents duplicate case-insensitive names, duplicate phone numbers, and duplicate case-insensitive emails for new contacts and updates (while allowing an edited contact to retain its own phone and email).
- **Input Validation:** Both client-side (`app.js` / HTML5 attributes) and server-side (`contact.c`) validation enforce:
  - **Name:** Required, non-whitespace, 1–99 characters.
  - **Phone:** Required, exactly 10 ASCII digits (`0–9`).
  - **Email:** Required, up to 127 characters, single `@`, valid local part (`<= 64` chars, no leading/trailing/consecutive dots), and dotted domain with a `>= 2`-character alphabetic top-level label.
- **Alphabetical Contact Display:** Contacts are always listed A–Z via BST in-order traversal, accompanied by a live contact counter.
- **Persistent Binary File Storage:** Changes are immediately saved to `data/contacts.dat` and restored automatically on server restart.
- **Responsive Interface:** Adapts cleanly across desktop (`> 860px` two-column workspace), tablet (`<= 860px` stacked panels), mobile (`<= 560px` card-style contact rows), and narrow viewports (`<= 380px`), with `prefers-reduced-motion` support.
- **Light and Dark Modes:** Header toggle switches between light and dark CSS color palettes (`data-theme`) and saves the user's preference in `localStorage`.

---

## 8. Data Storage

Contact records are stored in a custom binary file at `data/contacts.dat` (`STORAGE_DEFAULT_PATH` in [src/storage.h](src/storage.h)).

### Binary Format Layout (`src/storage.c`)
1. **Magic Header (8 bytes):** `'C','M','S','B','S','T','1','\0'` (`file_magic`)
2. **Format Version (4 bytes, little-endian `uint32_t`):** `STORAGE_FORMAT_VERSION` (`1`)
3. **Contact Count (4 bytes, little-endian `uint32_t`):** Number of stored records (`<= 100000`)
4. **Contact Records (`count * 260` bytes):** Each `Contact` writes fixed-size byte arrays:
   - `name[100]`
   - `phone[32]`
   - `email[128]`

### Persistence & File-Handling Functions
- **Saving (`storage_save`):**
  1. Opens a temporary file (`<path>.tmp`) using `fopen(temporary_path, "wb")`.
  2. Writes the header and count via `fwrite` (`write_bytes`, `write_u32`).
  3. Performs `bst_inorder_traverse(root, save_contact, &context)` to serialize contacts sequentially with `fwrite` (`write_contact`).
  4. Closes the stream (`fclose`) and atomically replaces `data/contacts.dat` using `MoveFileExA(..., MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)` on Windows (or `rename()` on POSIX systems). If any write fails, `remove(temporary_path)` cleans up the incomplete file.
- **Loading (`storage_load`):**
  1. Opens `data/contacts.dat` using `fopen(path, "rb")` (returning `STORAGE_STATUS_NOT_FOUND` cleanly if no file exists yet).
  2. Reads and verifies the magic header, version, and count via `fread` (`read_bytes`, `read_u32`).
  3. Reads each contact (`read_contact`) and validates it with `contact_is_valid()`, ensuring no trailing bytes remain (`fgetc(file) == EOF`).
  4. Sorts the array with `qsort` (`compare_contacts_by_name`), rejects duplicate names, and constructs a balanced BST using `insert_balanced()` + `bst_insert_restored()`.

---

## 9. Project Folder Structure

```text
Contact Management System/
├── data/
│   └── contacts.dat                   # Runtime binary database (created at runtime; ignored in Git)
├── frontend/
│   ├── app.js                         # Frontend state, fetch() API calls, validation, theme toggle
│   ├── index.html                     # Semantic HTML5 UI for adding, editing, and searching contacts
│   └── styles.css                     # Responsive CSS3 layout and Light/Dark theme variables
├── src/
│   ├── api.c                          # Mongoose event handler, JSON API routes, substring search
│   ├── api.h                          # Public server entry point declaration (api_server_run)
│   ├── bst.c                          # Binary Search Tree insert, search, update, delete, traversal
│   ├── bst.h                          # BST types, status codes, and public function declarations
│   ├── contact.c                      # Contact creation, field validation, case-insensitive compare
│   ├── contact.h                      # Contact struct capacities (100/32/128) and status codes
│   ├── main.c                         # Application entry point (binds to http://127.0.0.1:8000)
│   ├── mongoose.c                     # Embedded Mongoose 7.24 networking/HTTP/JSON implementation
│   ├── mongoose.h                     # Mongoose 7.24 header
│   ├── mongoose.LICENSE               # Mongoose GPL-2.0-only / commercial license notice
│   ├── storage.c                      # Binary .dat load/save and balanced BST restoration
│   └── storage.h                      # Storage path constant and status codes
├── .gitignore                         # Excludes binaries, .dat files, secrets, logs, editor files
├── README.md                          # Project documentation
├── Start Contact Management System.bat # Starts contact_manager.exe and opens the local browser
├── run_contact_manager_public.bat     # Optional localhost.run tunnel script (requires running server)
└── start_master_link.bat              # Starts server (if needed) and opens a localhost.run tunnel
```

---

## 10. Installation and Setup

### Prerequisites
- **Windows** with **MSYS2 UCRT64** (or a compatible **GCC** toolchain providing C11 and the `ws2_32` Windows Sockets library).
- A modern web browser.
- *(Optional, for temporary public sharing)* **Windows OpenSSH Client** (`ssh.exe`) on `PATH`.

### Compile with GCC (Windows / MSYS2 UCRT64)
Open an **MSYS2 UCRT64** terminal in the project root directory and run:

```sh
gcc -std=c11 -Wall -Wextra -Wpedantic -Isrc \
  src/main.c src/api.c src/contact.c src/bst.c src/storage.c src/mongoose.c \
  -lws2_32 -o contact_manager.exe
```

### Start the Server
Ensure a `data/` directory exists in the project root (for example, `mkdir -p data` on a fresh clone) and run the server **from the project root** so relative paths to `frontend/` and `data/contacts.dat` resolve properly:

```sh
mkdir -p data
./contact_manager.exe
```

Alternatively, on Windows you can double-click `Start Contact Management System.bat`, which launches `contact_manager.exe` and opens your default browser automatically once the server responds.

### Access the Application
Open your browser and navigate to:

```text
http://127.0.0.1:8000
```

Press `Ctrl+C` in the server terminal window to stop the server cleanly.

---

## 11. Temporary Public Access

For temporary cross-device or cross-network demonstrations, the repository includes optional Windows batch scripts that create an HTTPS reverse tunnel via **localhost.run** using Windows' built-in OpenSSH client (`ssh.exe`), forwarding public traffic to `127.0.0.1:8000`:

- **`run_contact_manager_public.bat`**: Verifies that `http://127.0.0.1:8000` is already running, prompts you to confirm that saved contacts are dummy data (`YES`), and starts an SSH tunnel to `localhost.run`.
- **`start_master_link.bat`**: Starts `contact_manager.exe` automatically if port `8000` is not yet listening, then opens an SSH tunnel via `nokey@localhost.run` and prints a temporary `https://...` URL in the terminal.

> [!WARNING]
> The application has **no authentication or login protection**. Anyone who obtains the temporary public link can view, add, edit, or delete contacts while the tunnel remains open. Only use temporary public tunnels with non-sensitive dummy data, and press `Ctrl+C` to close the tunnel immediately after testing.

---

## 12. Limitations and Future Scope

### Current Limitations
- **No Authentication or Authorization:** The web UI and HTTP API do not implement login, sessions, or access control; by default the server binds strictly to loopback (`127.0.0.1:8000`).
- **Plain HTTP Locally:** The embedded Mongoose server runs without built-in TLS (`TLS: none`); HTTPS is only provided externally when using a reverse tunnel such as `localhost.run`.
- **Unbalanced Runtime Mutations:** While `storage_load()` builds a balanced BST on startup, runtime insertions and deletions use a standard BST without self-balancing rotations.
- **Name-Only Tree Indexing:** Exact BST lookup is keyed by name; partial-name searches (`GET /api/contacts?name=...`) and phone/email duplicate checks scan all nodes (`O(n)`).
- **Fixed Capacities & ASCII Case Folding:** Contact names (`99` chars), phone numbers (`10` digits), and emails (`127` chars) have fixed capacities, and case-insensitive comparisons fold ASCII `A–Z` only.
- **Relative Working Directory Assumption:** `contact_manager.exe` expects to be launched from the project root and assumes the `data/` directory already exists when writing `data/contacts.dat.tmp`.

### Possible Future Improvements
- Convert the BST into a self-balancing **AVL** or **Red-Black Tree** to guarantee `O(log n)` height across heavy runtime edits.
- Add authentication/session support and optional TLS termination if deploying beyond local use.
- Extend search to support filtering by phone number and email address.
- Support CSV / vCard import and export for contact portability.
- Automatically create the `data/` directory on startup if it does not exist.

---

## 13. Conclusion

This Contact Management System demonstrates how a classic **Binary Search Tree** implemented in **C** can power a complete, persistent web application. By combining BST-ordered in-memory operations, strict validation, atomic-replace binary `.dat` persistence, an embedded **Mongoose** HTTP/JSON server, and a responsive light/dark **HTML/CSS/JavaScript** frontend, the project provides a clean and practical full-stack reference implementation.

---

## Dependency License Notice

This project bundles **Mongoose 7.24** source files (`src/mongoose.c` and `src/mongoose.h`). Per `src/mongoose.LICENSE`, Mongoose is dual-licensed under **GPL-2.0-only** or a commercial license. Review the license terms before redistributing this project.
