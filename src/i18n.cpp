#include "i18n.hpp"
#include "project.hpp"

#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;

namespace f1ux_tui {

const char* tr(Lang lang, MsgId id) {
    switch (id) {
        case MsgId::WelcomeSubtitle:
            if (lang == Lang::Ru) return "F1UX TERMINAL IDE  //  ИНДУСТРИАЛЬНАЯ РЕДАКЦИЯ";
            if (lang == Lang::Zh) return "F1UX 终端集成开发环境  //  工业级系统版";
            return "F1UX TERMINAL IDE  //  INDUSTRIAL SYSTEMS EDITION";

        case MsgId::BtnCreateProject:
            if (lang == Lang::Ru) return "[+] Создать новый проект F1ux";
            if (lang == Lang::Zh) return "[+] 新建 F1ux 项目";
            return "[+] Create New F1ux Project";

        case MsgId::BtnOpenPath:
            if (lang == Lang::Ru) return "[>] Открыть проект / .f1xproj / файл";
            if (lang == Lang::Zh) return "[>] 打开项目 / .f1xproj / 文件";
            return "[>] Open Project / .f1xproj / File";

        case MsgId::BtnCheckUpdates:
            if (lang == Lang::Ru) return "[R] Проверить обновления";
            if (lang == Lang::Zh) return "[R] 检查更新";
            return "[R] Check for Updates";

        case MsgId::BtnInstallCompiler:
            if (lang == Lang::Ru) return "[I] Установить / собрать компилятор f1ux";
            if (lang == Lang::Zh) return "[I] 安装 / 编译 f1ux 编译器 (GitHub)";
            return "[I] Install / Build f1ux Compiler (GitHub)";

        case MsgId::BtnLanguage:
            if (lang == Lang::Ru) return "[L] Язык: Русский (EN / RU / 中文)";
            if (lang == Lang::Zh) return "[L] 语言: 中文 (EN / RU / 中文)";
            return "[L] Language: English (EN / RU / 中文)";

        case MsgId::RecentProjects:
            if (lang == Lang::Ru) return "НЕДАВНИЕ ПРОЕКТЫ:";
            if (lang == Lang::Zh) return "最近项目:";
            return "RECENT PROJECTS:";

        case MsgId::NoRecentProjects:
            if (lang == Lang::Ru) return "  (нет недавних проектов)";
            if (lang == Lang::Zh) return "  (暂无最近项目)";
            return "  (no recent projects yet)";

        case MsgId::CompilerInstalling:
            if (lang == Lang::Ru) return "Компилятор: загрузка и сборка из hecan3d/f1ux...";
            if (lang == Lang::Zh) return "编译器: 正在从 hecan3d/f1ux 克隆并编译...";
            return "Compiler: installing/building from hecan3d/f1ux...";

        case MsgId::CompilerFound:
            if (lang == Lang::Ru) return "Компилятор: ";
            if (lang == Lang::Zh) return "编译器: ";
            return "Compiler: ";

        case MsgId::CompilerNotFound:
            if (lang == Lang::Ru) return "Компилятор: НЕ НАЙДЕН (нажмите Установить выше)";
            if (lang == Lang::Zh) return "编译器: 未找到 (请选择上方安装/编译)";
            return "Compiler: NOT FOUND (select Install above to clone & build)";

        case MsgId::WelcomeHint:
            if (lang == Lang::Ru) return " Стрелки/Мышь: Выбор  |  Enter: Открыть  |  F9: Язык  |  Ctrl+Q: Выход ";
            if (lang == Lang::Zh) return " 方向键/鼠标: 选择  |  Enter: 打开  |  F9: 切换语言  |  Ctrl+Q: 退出 ";
            return " Up/Down/Click: Select  |  Enter: Open  |  F9: Lang  |  Ctrl+Q: Quit ";

        case MsgId::PaneProject:
            if (lang == Lang::Ru) return "ПРОЕКТ";
            if (lang == Lang::Zh) return "项目";
            return "PROJECT";

        case MsgId::PaneTerminal:
            if (lang == Lang::Ru) return "ТЕРМИНАЛ / ДИАГНОСТИКА";
            if (lang == Lang::Zh) return "终端 / 诊断";
            return "TERMINAL / DIAGNOSTICS";

        case MsgId::PaneTerminalRunning:
            if (lang == Lang::Ru) return "ТЕРМИНАЛ / ДИАГНОСТИКА [ВЫПОЛНЕНИЕ]";
            if (lang == Lang::Zh) return "终端 / 诊断 [运行中]";
            return "TERMINAL / DIAGNOSTICS [RUNNING]";

        case MsgId::StatusIndent:
            if (lang == Lang::Ru) return "ОТСТУП: 4 ПРОБЕЛА";
            if (lang == Lang::Zh) return "缩进: 4 空格";
            return "INDENT: 4 SPACES";

        case MsgId::StatusHint:
            if (lang == Lang::Ru) return "^S Проверить  F5 Запуск  F6 Релиз  F7 Бенч  ^F Поиск  ^H Главная  ^Q Выход ";
            if (lang == Lang::Zh) return "^S 检查  F5 运行  F6 发布  F7 基准  ^F 查找  ^H 主页  ^Q 退出 ";
            return "^S Check  F5 Run  F6 Rel  F7 Bench  ^F Find  ^H Home  ^Q Quit ";

        case MsgId::ModalUnsavedTitle:
            if (lang == Lang::Ru) return "НЕСОХРАНЁННЫЕ ИЗМЕНЕНИЯ";
            if (lang == Lang::Zh) return "未保存的更改";
            return "UNSAVED CHANGES";

        case MsgId::ModalUnsavedPrompt:
            if (lang == Lang::Ru) return "Сохранить перед выходом? [Y] Да / [N] Нет / [Esc] Отмена";
            if (lang == Lang::Zh) return "退出前是否保存更改? [Y] 是 / [N] 否 / [Esc] 取消";
            return "Save changes before exit? [Y]es / [N]o / [Esc] Cancel";

        case MsgId::ModalNoCompilerTitle:
            if (lang == Lang::Ru) return "КОМПИЛЯТОР НЕ НАЙДЕН";
            if (lang == Lang::Zh) return "未找到编译器";
            return "COMPILER NOT FOUND";

        case MsgId::ModalNoCompilerPrompt:
            if (lang == Lang::Ru) return "Скачать и собрать f1ux с GitHub? [Y] Да / [N] Нет";
            if (lang == Lang::Zh) return "是否从 GitHub 克隆并编译 f1ux? [Y] 是 / [N] 否";
            return "Clone & build f1ux from GitHub? [Y]es / [N]o";

        case MsgId::ModalDeleteTitle:
            if (lang == Lang::Ru) return "УДАЛЕНИЕ";
            if (lang == Lang::Zh) return "删除";
            return "DELETE";

        case MsgId::ModalDeletePrompt:
            if (lang == Lang::Ru) return "Удалить выбранный элемент? [Y] Да / [N] Нет";
            if (lang == Lang::Zh) return "确定删除选中项? [Y] 是 / [N] 否";
            return "Delete selected item? [Y]es / [N]o";

        case MsgId::ModalNewFileTitle:
            if (lang == Lang::Ru) return "НОВЫЙ ФАЙЛ";
            if (lang == Lang::Zh) return "新建文件";
            return "NEW FILE";

        case MsgId::ModalRenameTitle:
            if (lang == Lang::Ru) return "ПЕРЕИМЕНОВАТЬ";
            if (lang == Lang::Zh) return "重命名";
            return "RENAME";

        case MsgId::ModalCreateProjTitle:
            if (lang == Lang::Ru) return "СОЗДАТЬ ПРОЕКТ";
            if (lang == Lang::Zh) return "新建项目";
            return "CREATE PROJECT";

        case MsgId::ModalOpenPathTitle:
            if (lang == Lang::Ru) return "ОТКРЫТЬ ПРОЕКТ / ФАЙЛ";
            if (lang == Lang::Zh) return "打开项目 / 文件";
            return "OPEN PROJECT / FILE";

        case MsgId::ModalFindTitle:
            if (lang == Lang::Ru) return "ПОИСК";
            if (lang == Lang::Zh) return "查找";
            return "FIND";

        case MsgId::ModalGotoTitle:
            if (lang == Lang::Ru) return "ПЕРЕЙТИ К СТРОКЕ";
            if (lang == Lang::Zh) return "跳转到行";
            return "GO TO LINE";

        case MsgId::PromptName:
            if (lang == Lang::Ru) return "Имя: ";
            if (lang == Lang::Zh) return "文件名: ";
            return "Name: ";

        case MsgId::PromptNewName:
            if (lang == Lang::Ru) return "Новое имя: ";
            if (lang == Lang::Zh) return "新名称: ";
            return "New name: ";

        case MsgId::PromptProjDir:
            if (lang == Lang::Ru) return "Папка проекта: ";
            if (lang == Lang::Zh) return "项目目录: ";
            return "Project dir: ";

        case MsgId::PromptPath:
            if (lang == Lang::Ru) return "Путь: ";
            if (lang == Lang::Zh) return "路径: ";
            return "Path: ";

        case MsgId::PromptSearch:
            if (lang == Lang::Ru) return "Найти: ";
            if (lang == Lang::Zh) return "查找: ";
            return "Search: ";

        case MsgId::PromptLineNum:
            if (lang == Lang::Ru) return "Строка №: ";
            if (lang == Lang::Zh) return "行号: ";
            return "Line #: ";

        case MsgId::FileBrowserTitle:
            if (lang == Lang::Ru) return "ВЫБОР ПРОЕКТА / ФАЙЛА";
            if (lang == Lang::Zh) return "选择项目 / 文件";
            return "OPEN PROJECT / FILE";

        case MsgId::FileBrowserOpenDir:
            if (lang == Lang::Ru) return "[Открыть текущую папку как проект]";
            if (lang == Lang::Zh) return "[将当前目录作为项目打开]";
            return "[Open current folder as project]";

        case MsgId::FileBrowserHint:
            if (lang == Lang::Ru) return " Enter/Клик: Открыть  |  Backspace: Вверх  |  O: Открыть папку  |  Esc: Назад ";
            if (lang == Lang::Zh) return " Enter/点击: 打开  |  Backspace: 上级  |  O: 打开当前目录  |  Esc: 返回 ";
            return " Enter/Click: Open  |  Backspace: Up  |  O: Open Dir  |  Esc: Back ";

        case MsgId::ExitProjectLabel:
            if (lang == Lang::Ru) return "Проект: ";
            if (lang == Lang::Zh) return "项目: ";
            return "Project: ";
    }
    return "";
}

Lang load_saved_lang() {
    fs::path file = fs::path(RecentProjects::config_dir()) / "lang.txt";
    std::ifstream ifs(file);
    if (!ifs.is_open()) return Lang::En;
    std::string s;
    std::getline(ifs, s);
    if (!s.empty() && s.back() == '\r') s.pop_back();
    if (s == "ru") return Lang::Ru;
    if (s == "zh") return Lang::Zh;
    return Lang::En;
}

void save_lang(Lang lang) {
    std::error_code ec;
    fs::path dir(RecentProjects::config_dir());
    fs::create_directories(dir, ec);
    std::ofstream ofs(dir / "lang.txt", std::ios::trunc);
    if (!ofs.is_open()) return;
    if (lang == Lang::Ru) ofs << "ru\n";
    else if (lang == Lang::Zh) ofs << "zh\n";
    else ofs << "en\n";
}

Lang next_lang(Lang lang) {
    if (lang == Lang::En) return Lang::Ru;
    if (lang == Lang::Ru) return Lang::Zh;
    return Lang::En;
}

} // namespace f1ux_tui
