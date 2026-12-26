const vscode = require('vscode');
const { LanguageClient, TransportKind } = require('vscode-languageclient/node');

let client;

function activate(context) {
    const config = vscode.workspace.getConfiguration('rosetta.lsp');
    const serverPath = config.get('serverPath') || 'lspiigs';
    const serverArgs = config.get('args') || [];

    const serverOptions = {
        command: serverPath,
        args: serverArgs,
        transport: TransportKind.stdio
    };

    const clientOptions = {
        documentSelector: [{ scheme: 'file', language: 'mpw-asm' }],
        outputChannelName: 'Rosetta LSP'
    };

    client = new LanguageClient(
        'lspiigs',
        'Rosetta Language Server',
        serverOptions,
        clientOptions
    );

    context.subscriptions.push(client.start());
}

function deactivate() {
    if (!client) {
        return undefined;
    }
    return client.stop();
}

module.exports = { activate, deactivate };
