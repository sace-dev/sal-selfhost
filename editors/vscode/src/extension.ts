import * as vscode from "vscode";
import {
  LanguageClient,
  LanguageClientOptions,
  ServerOptions,
} from "vscode-languageclient/node";

let client: LanguageClient | undefined;

export function activate(context: vscode.ExtensionContext): void {
  const config = vscode.workspace.getConfiguration("sal");
  const command = config.get<string>("lsp.path", "sal");
  const args = config.get<string[]>("lsp.args", ["lsp"]);

  const serverOptions: ServerOptions = {
    command,
    args,
  };

  const clientOptions: LanguageClientOptions = {
    documentSelector: [{ scheme: "file", language: "sal" }],
    synchronize: {
      fileEvents: vscode.workspace.createFileSystemWatcher("**/*.sal"),
    },
  };

  client = new LanguageClient(
    "sal-lsp",
    "SAL Language Server",
    serverOptions,
    clientOptions,
  );

  context.subscriptions.push({
    dispose: () => {
      void deactivate();
    },
  });

  void client.start();
}

export function deactivate(): Thenable<void> | undefined {
  if (!client) {
    return undefined;
  }
  const active = client;
  client = undefined;
  return active.stop();
}
