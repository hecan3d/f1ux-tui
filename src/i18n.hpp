#pragma once

#include <string>

namespace f1ux_tui {

enum class Lang {
    En = 0,
    Ru = 1,
    Zh = 2
};

enum class MsgId {
    WelcomeSubtitle,
    BtnCreateProject,
    BtnOpenPath,
    BtnCheckUpdates,
    BtnInstallCompiler,
    BtnLanguage,
    RecentProjects,
    NoRecentProjects,
    CompilerInstalling,
    CompilerFound,
    CompilerNotFound,
    WelcomeHint,
    PaneProject,
    PaneTerminal,
    PaneTerminalRunning,
    StatusIndent,
    StatusHint,
    ModalUnsavedTitle,
    ModalUnsavedPrompt,
    ModalNoCompilerTitle,
    ModalNoCompilerPrompt,
    ModalDeleteTitle,
    ModalDeletePrompt,
    ModalNewFileTitle,
    ModalRenameTitle,
    ModalCreateProjTitle,
    ModalOpenPathTitle,
    ModalFindTitle,
    ModalGotoTitle,
    PromptName,
    PromptNewName,
    PromptProjDir,
    PromptPath,
    PromptSearch,
    PromptLineNum,
    FileBrowserTitle,
    FileBrowserOpenDir,
    FileBrowserHint,
    ExitProjectLabel
};

const char* tr(Lang lang, MsgId id);
Lang load_saved_lang();
void save_lang(Lang lang);
Lang next_lang(Lang lang);

} // namespace f1ux_tui
