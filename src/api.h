#ifndef API_H
#define API_H

int api_server_run(
    const char *listen_url,
    const char *frontend_directory,
    const char *storage_path
);

#endif