const API_BASE = "/api/contacts";

const contactForm = document.querySelector("#contact-form");
const nameInput = document.querySelector("#contact-name");
const phoneInput = document.querySelector("#contact-phone");
const emailInput = document.querySelector("#contact-email");
const formTitle = document.querySelector("#form-title");
const submitLabel = document.querySelector("#submit-label");
const cancelEditButton = document.querySelector("#cancel-edit");
const submitButton = document.querySelector("#submit-contact");
const themeToggle = document.querySelector("#theme-toggle");
const themeToggleLabel = document.querySelector("#theme-toggle-label");
const searchForm = document.querySelector("#search-form");
const searchInput = document.querySelector("#search-name");
const clearSearchButton = document.querySelector("#clear-search");
const directoryContent = document.querySelector("#directory-content");
const loadingState = document.querySelector("#loading-state");
const contactTable = document.querySelector("#contact-table");
const contactList = document.querySelector("#contact-list");
const emptyState = document.querySelector("#empty-state");
const emptyTitle = document.querySelector("#empty-title");
const emptyDescription = document.querySelector("#empty-description");
const contactCount = document.querySelector("#contact-count");
const contactCountLabel = document.querySelector("#contact-count-label");
const statusMessage = document.querySelector("#app-status");

let contacts = [];
let editingName = null;
let busy = false;
const THEME_STORAGE_KEY = "contact-manager-theme";
const THEME_COLORS = {
  light: "#F7F3F8",
  dark: "#25212B"
};

class ApiError extends Error {
  constructor(message, status) {
    super(message);
    this.name = "ApiError";
    this.status = status;
  }
}

function setStatus(message, kind = "info") {
  if (!message) {
    statusMessage.hidden = true;
    statusMessage.textContent = "";
    statusMessage.className = "status-message";
    return;
  }

  statusMessage.hidden = false;
  statusMessage.textContent = message;
  statusMessage.className = `status-message status-${kind}`;
}

function applyTheme(theme) {
  const isDark = theme === "dark";
  document.documentElement.dataset.theme = theme;
  themeToggle.setAttribute("aria-pressed", String(isDark));
  themeToggle.setAttribute("aria-label", `Switch to ${isDark ? "light" : "dark"} theme`);
  themeToggleLabel.textContent = isDark ? "Light mode" : "Dark mode";
  document.querySelector('meta[name="theme-color"]').content = THEME_COLORS[theme];
}

function initializeTheme() {
  let theme = "light";

  try {
    const savedTheme = window.localStorage.getItem(THEME_STORAGE_KEY);
    if (savedTheme === "light" || savedTheme === "dark") {
      theme = savedTheme;
    }
  } catch {
    setStatus("The saved theme preference could not be loaded.", "error");
  }

  applyTheme(theme);
}

initializeTheme();

themeToggle.addEventListener("click", () => {
  const theme = document.documentElement.dataset.theme === "dark" ? "light" : "dark";
  applyTheme(theme);

  try {
    window.localStorage.setItem(THEME_STORAGE_KEY, theme);
    setStatus("");
  } catch {
    setStatus("Theme changed, but the preference could not be saved.", "error");
  }
});

function setBusy(value) {
  busy = value;
  directoryContent.setAttribute("aria-busy", String(value));

  [
    nameInput,
    phoneInput,
    emailInput,
    submitButton,
    cancelEditButton,
    searchInput,
    clearSearchButton,
    searchForm.querySelector('button[type="submit"]')
  ].forEach((control) => {
    control.disabled = value;
  });

  contactList.querySelectorAll(".contact-action").forEach((button) => {
    button.disabled = value;
  });
}

async function request(path, options = {}) {
  let response;

  try {
    response = await fetch(path, {
      ...options,
      headers: {
        Accept: "application/json",
        ...(options.body ? { "Content-Type": "application/json" } : {}),
        ...options.headers
      }
    });
  } catch {
    throw new Error("Could not reach the C server. Check that it is running and try again.");
  }

  let payload;
  try {
    payload = await response.json();
  } catch {
    throw new Error("The server returned an unreadable response.");
  }

  if (!response.ok) {
    const message = typeof payload.error === "string"
      ? payload.error
      : `The request failed with status ${response.status}.`;
    throw new ApiError(message, response.status);
  }

  return payload;
}

function updateContactCount(count) {
  contactCount.textContent = String(count);
  contactCountLabel.textContent = count === 1 ? "contact saved" : "contacts saved";
}

function initialsFor(name) {
  const words = name.trim().split(/\s+/).filter(Boolean);
  if (words.length === 0) {
    return "?";
  }
  if (words.length === 1) {
    return words[0].slice(0, 2).toUpperCase();
  }
  return `${words[0][0]}${words[words.length - 1][0]}`.toUpperCase();
}

function createTextElement(tagName, className, text) {
  const element = document.createElement(tagName);
  element.className = className;
  element.textContent = text;
  return element;
}

function createActionButton(label, className, action) {
  const button = document.createElement("button");
  button.type = "button";
  button.className = `contact-action ${className}`;
  button.textContent = label;
  button.disabled = busy;
  button.addEventListener("click", action);
  return button;
}

function renderContact(contact) {
  const row = document.createElement("tr");
  row.className = "contact-row";

  const avatar = createTextElement("span", "contact-avatar", initialsFor(contact.name));
  avatar.setAttribute("aria-hidden", "true");

  const nameCell = document.createElement("td");
  nameCell.className = "contact-name-cell";
  nameCell.dataset.label = "Name";

  const identity = document.createElement("div");
  identity.className = "contact-identity";

  const info = document.createElement("div");
  info.className = "contact-info";
  info.append(createTextElement("span", "contact-name", contact.name));
  identity.append(avatar, info);
  nameCell.append(identity);

  const phoneCell = createTextElement("td", "contact-phone", contact.phone);
  phoneCell.dataset.label = "Phone Number";

  const emailCell = createTextElement("td", "contact-email", contact.email);
  emailCell.dataset.label = "Email Address";

  const actionsCell = document.createElement("td");
  actionsCell.className = "contact-actions-cell";
  actionsCell.dataset.label = "Actions";

  const actions = document.createElement("div");
  actions.className = "contact-actions";
  actions.append(
    createActionButton("Edit", "contact-action-edit", () => beginEdit(contact)),
    createActionButton("Delete", "contact-action-delete", () => deleteContact(contact))
  );
  actionsCell.append(actions);

  row.append(nameCell, phoneCell, emailCell, actionsCell);
  return row;
}

function renderContacts(items, searchedName = "") {
  contactList.replaceChildren();

  if (items.length > 0) {
    items.forEach((contact) => contactList.append(renderContact(contact)));
    contactTable.hidden = false;
    emptyState.hidden = true;
    loadingState.hidden = true;
    return;
  }

  contactTable.hidden = true;
  loadingState.hidden = true;
  emptyState.hidden = false;

  if (searchedName) {
    emptyTitle.textContent = "Contact not found";
    emptyDescription.textContent = `No contact matched "${searchedName}".`;
  } else if (contacts.length === 0) {
    emptyTitle.textContent = "Your directory starts here";
    emptyDescription.textContent = "Add someone you'd like to keep close.";
  } else {
    emptyTitle.textContent = "No contacts to show";
    emptyDescription.textContent = "Try another name or clear your search.";
  }
}

async function fetchAllContacts() {
  const payload = await request(API_BASE);
  if (!payload || !Array.isArray(payload.contacts)) {
    throw new Error("The server response did not contain a contact list.");
  }
  contacts = payload.contacts;
  updateContactCount(contacts.length);
  return contacts;
}

function resetSearch() {
  searchInput.value = "";
  clearSearchButton.hidden = true;
  renderContacts(contacts);
}

function resetContactForm() {
  contactForm.reset();
  editingName = null;
  formTitle.textContent = "Add a contact";
  submitLabel.textContent = "Add contact";
  cancelEditButton.hidden = true;
}

function beginEdit(contact) {
  if (busy) {
    return;
  }

  editingName = contact.name;
  nameInput.value = contact.name;
  phoneInput.value = contact.phone;
  emailInput.value = contact.email;
  formTitle.textContent = "Edit contact";
  submitLabel.textContent = "Save changes";
  cancelEditButton.hidden = false;
  setStatus(`Editing ${contact.name}.`, "info");
  nameInput.focus();
}

async function refreshAfterChange(successMessage) {
  resetSearch();
  try {
    await fetchAllContacts();
    renderContacts(contacts);
    setStatus(successMessage, "success");
  } catch (error) {
    setStatus(`The change was saved, but the directory could not refresh: ${error.message}`, "error");
  }
}

contactForm.addEventListener("submit", async (event) => {
  event.preventDefault();
  if (busy) {
    return;
  }

  const contact = {
    name: nameInput.value.trim(),
    phone: phoneInput.value,
    email: emailInput.value.trim()
  };
  nameInput.value = contact.name;
  emailInput.value = contact.email;

  if (!contact.name) {
    setStatus("Enter a contact name.", "error");
    nameInput.focus();
    return;
  }
  if (!contact.phone) {
    setStatus("Enter a phone number.", "error");
    phoneInput.focus();
    return;
  }
  if (!/^[0-9]{10}$/.test(contact.phone)) {
    setStatus("Phone number must contain exactly 10 digits.", "error");
    phoneInput.focus();
    return;
  }
  if (!contact.email) {
    setStatus("Enter an email address.", "error");
    emailInput.focus();
    return;
  }
  if (!emailInput.validity.valid) {
    setStatus("Enter a valid email address, such as name@example.com.", "error");
    emailInput.focus();
    return;
  }
  if (!contactForm.checkValidity()) {
    contactForm.reportValidity();
    return;
  }

  const wasEditing = editingName !== null;
  const path = wasEditing
    ? `${API_BASE}?name=${encodeURIComponent(editingName)}`
    : API_BASE;

  setBusy(true);
  setStatus("");
  try {
    await request(path, {
      method: wasEditing ? "PUT" : "POST",
      body: JSON.stringify(contact)
    });
    resetContactForm();
    await refreshAfterChange(wasEditing ? "Contact updated." : "Contact added.");
  } catch (error) {
    setStatus(error.message, "error");
  } finally {
    setBusy(false);
  }
});

cancelEditButton.addEventListener("click", () => {
  if (busy) {
    return;
  }
  resetContactForm();
  setStatus("Editing cancelled.", "info");
  nameInput.focus();
});

searchForm.addEventListener("submit", async (event) => {
  event.preventDefault();
  if (busy) {
    return;
  }

  const name = searchInput.value.trim();
  if (!name) {
    setStatus("Enter a name to search.", "error");
    searchInput.focus();
    return;
  }

  setBusy(true);
  setStatus("");
  clearSearchButton.hidden = false;
  try {
    const payload = await request(`${API_BASE}?name=${encodeURIComponent(name)}`);
    const matches = Array.isArray(payload.contacts)
      ? payload.contacts
      : payload.contact && typeof payload.contact === "object"
        ? [payload.contact]
        : null;
    if (matches === null) {
      throw new Error("The server response did not contain a contact list.");
    }
    renderContacts(matches, name);
    const count = matches.length;
    setStatus(`Found ${count} matching contact${count === 1 ? "" : "s"}.`, "success");
  } catch (error) {
    if (error instanceof ApiError && error.status === 404) {
      renderContacts([], name);
      setStatus("Contact not found.", "info");
    } else {
      setStatus(error.message, "error");
    }
  } finally {
    setBusy(false);
  }
});

searchInput.addEventListener("input", () => {
  clearSearchButton.hidden = searchInput.value.length === 0;
});

clearSearchButton.addEventListener("click", () => {
  if (busy) {
    return;
  }
  resetSearch();
  setStatus("Showing all contacts.", "info");
});

async function deleteContact(contact) {
  if (busy || !window.confirm(`Delete ${contact.name} from your contacts?`)) {
    return;
  }

  setBusy(true);
  setStatus("");
  try {
    await request(`${API_BASE}?name=${encodeURIComponent(contact.name)}`, {
      method: "DELETE"
    });
    if (editingName === contact.name) {
      resetContactForm();
    }
    await refreshAfterChange("Contact deleted.");
  } catch (error) {
    setStatus(error.message, "error");
  } finally {
    setBusy(false);
  }
}

async function initialize() {
  directoryContent.setAttribute("aria-busy", "true");
  try {
    await fetchAllContacts();
    renderContacts(contacts);
  } catch (error) {
    loadingState.hidden = true;
    emptyState.hidden = false;
    emptyTitle.textContent = "Could not load your directory";
    emptyDescription.textContent = "Check that the C server is running, then reload this page.";
    setStatus(error.message, "error");
  } finally {
    directoryContent.setAttribute("aria-busy", "false");
  }
}

initialize();