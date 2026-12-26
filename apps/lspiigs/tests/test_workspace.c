#include "lsp_workspace.h"
#include <stdio.h>

void lsp_send_message(const char *content) {
    (void)content;
}

static int fail(const char *msg) {
    fprintf(stderr, "test_workspace: %s\n", msg);
    return 1;
}

int main(void) {
    lsp_workspace_init();

    const char *json =
        "{\"params\":{\"workspaceFolders\":["
        "{\"uri\":\"file:///root/a\"},"
        "{\"uri\":\"file:///root/b\"}"
        "]}}";

    lsp_workspace_set_from_initialize(json);
    if (lsp_workspace_count() != 2) return fail("folder count");
    if (!lsp_workspace_get(0) || !lsp_workspace_get(1)) return fail("folder get");

    const char *change =
        "{\"params\":{\"event\":{\"added\":[{\"uri\":\"file:///root/c\"}],"
        "\"removed\":[{\"uri\":\"file:///root/a\"}]}}}";

    lsp_workspace_apply_change(change);
    if (lsp_workspace_count() != 2) return fail("folder change count");

    lsp_workspace_shutdown();
    return 0;
}
