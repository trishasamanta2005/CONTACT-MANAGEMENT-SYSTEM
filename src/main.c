#include "api.h"
#include "storage.h"

int main(void)
{
    return api_server_run(
        "http://127.0.0.1:8000",
        "frontend",
        STORAGE_DEFAULT_PATH
    );
}