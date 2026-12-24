#include "dashboard.h"

#include "cli.h"
#include "core/platform/fs.h"
#include "scene/scene.h"
#include "serialization/json.h"

#include <cctype>
#include <iostream>
#include <memory>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace neon::cli {
namespace {

struct CommandResult {
    int status = 0;
    std::string output;
};

bool tokenize(const std::string& line, std::vector<std::string>& tokens, std::string& error) {
    tokens.clear();
    error.clear();
    std::string current;
    char quote = 0;
    bool started = false;
    for (size_t i = 0; i < line.size(); ++i) {
        const char c = line[i];
        if (quote != 0) {
            if (c == quote) {
                quote = 0;
            } else if (c == '\\' && quote == '"' && i + 1 < line.size() &&
                       (line[i + 1] == '"' || line[i + 1] == '\\')) {
                current += line[++i];
            } else {
                current += c;
            }
            started = true;
            continue;
        }
        if (c == '\\' && i + 1 < line.size() &&
            (line[i + 1] == '"' || line[i + 1] == '\\' || line[i + 1] == '\'' ||
             std::isspace(static_cast<unsigned char>(line[i + 1])))) {
            current += line[++i];
            started = true;
        } else if (c == '\'' || c == '"') {
            quote = c;
            started = true;
        } else if (std::isspace(static_cast<unsigned char>(c))) {
            if (started) {
                tokens.push_back(current);
                current.clear();
                started = false;
            }
        } else {
            current += c;
            started = true;
        }
    }
    if (quote != 0) {
        error = "unterminated quote";
        return false;
    }
    if (started) tokens.push_back(current);
    return true;
}

class StreamCapture {
public:
    StreamCapture()
        : old_out_(std::cout.rdbuf(output_.rdbuf())), old_err_(std::cerr.rdbuf(error_.rdbuf())) {}
    ~StreamCapture() {
        std::cout.rdbuf(old_out_);
        std::cerr.rdbuf(old_err_);
    }

    std::string text() const { return output_.str() + error_.str(); }

private:
    std::ostringstream output_;
    std::ostringstream error_;
    std::streambuf* old_out_;
    std::streambuf* old_err_;
};

class Dashboard {
public:
    Dashboard() : scene_(std::make_unique<scene::Scene>("Untitled")) {}

    int run() {
        std::string line;
        while (true) {
            render();
            if (!std::getline(std::cin, line)) {
                std::cout << "\nInput closed; dashboard stopped.\n";
                return 0;
            }
            std::vector<std::string> tokens;
            std::string error;
            if (!tokenize(line, tokens, error)) {
                log("input error: " + error);
                continue;
            }
            if (tokens.empty()) continue;
            if (tokens[0] == "quit" || tokens[0] == "exit") return 0;
            handle(tokens);
        }
    }

    void print_snapshot() const {
        json::Value root(json::Type::Object);
        root["operation"] = json::Value("dashboard.snapshot");
        root["scene"] = json::Value(scene_->name());
        root["entities"] = json::Value(static_cast<double>(scene_->entity_count()));
        root["scene_path"] = json::Value(current_path_);
        root["working_directory"] = json::Value(fs::cwd());
        root["gpu_status"] = json::Value("unavailable: no rendering backend is configured");
        root["rendering_status"] = json::Value("CPU scene inspector only");
        json::Value commands(json::Type::Array);
        for (const char* command : {"scene new", "scene load", "scene save", "scene validate",
                                    "scene entity", "assets validate", "audio test", "ai test",
                                    "profile --cpu", "run", "help", "quit"})
            commands.push_back(json::Value(command));
        root["commands"] = std::move(commands);
        std::cout << json::stringify(root, 2) << '\n';
    }

private:
    void log(const std::string& text) {
        std::istringstream stream(text);
        std::string line;
        while (std::getline(stream, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (!line.empty()) history_.push_back(line);
        }
        if (history_.size() > 100) history_.erase(history_.begin(), history_.end() - 100);
    }

    void render() const {
        std::cout << "\n+------------------------------------------------------------------------------+\n"
                  << "| NEON EDITOR                         CPU scene inspector                 |\n"
                  << "+----------------------------+---------------------------------------------+\n"
                  << "| Scene                      | " << scene_->name() << "\n"
                  << "| Entities                   | " << scene_->entity_count() << "\n"
                  << "| Scene path                 | "
                  << (current_path_.empty() ? "<unsaved>" : current_path_) << "\n"
                  << "| Working directory          | " << fs::cwd() << "\n"
                  << "| Rendering                  | unavailable: no GPU backend configured\n"
                  << "+----------------------------+---------------------------------------------+\n"
                  << "| Commands: scene new/load/save/validate/entity, assets validate,        |\n"
                  << "| audio test, ai test, profile --cpu, run <command>, help, quit          |\n"
                  << "+------------------------------------------------------------------------------+\n";
        const size_t first = history_.size() > 6 ? history_.size() - 6 : 0;
        for (size_t i = first; i < history_.size(); ++i) std::cout << history_[i] << '\n';
        std::cout << "neon-editor> " << std::flush;
    }

    CommandResult execute(const std::vector<std::string>& args) {
        if (args.empty()) return {2, "no command supplied\n"};
        if (args[0] == "dashboard") return {2, "nested dashboard commands are not allowed\n"};
        StreamCapture capture;
        const int status = neon::cli::run(args);
        return {status, capture.text()};
    }

    void report(const CommandResult& result) {
        if (!result.output.empty()) log(result.output);
        else log("command completed with exit code " + std::to_string(result.status));
        if (result.status != 0) log("command failed with exit code " + std::to_string(result.status));
    }

    void help() {
        log("NEON EDITOR commands\n"
            "  scene new <name>             Create an in-memory scene\n"
            "  scene entity <name>          Add a named entity with a transform\n"
            "  scene load <path>            Load and validate a JSON scene\n"
            "  scene save [path]            Save the current scene\n"
            "  scene validate [path]        Validate the current or supplied scene\n"
            "  assets validate [path]       Validate assets through the CLI\n"
            "  audio test                   Synthesize the default test WAV\n"
            "  ai test                      Execute the AI self-check\n"
            "  profile --cpu                Run measured CPU profiling\n"
            "  run <neon command>           Run any other headless CLI command\n"
            "  history                      Show the complete output history\n"
            "  help                         Show this help\n"
            "  clear                        Clear the output history\n"
            "  quit                         Close the dashboard");
    }

    void scene_command(const std::vector<std::string>& tokens) {
        if (tokens.size() < 2) {
            log("usage: scene <new|entity|load|save|validate> [arguments]");
            return;
        }
        const std::string& operation = tokens[1];
        if (operation == "new" && tokens.size() == 3 && !tokens[2].empty()) {
            scene_ = std::make_unique<scene::Scene>(tokens[2]);
            current_path_.clear();
            log("created in-memory scene: " + scene_->name());
            return;
        }
        if (operation == "entity" && tokens.size() == 3 && !tokens[2].empty()) {
            const auto entity = scene_->create_entity(tokens[2]);
            log("created entity " + std::to_string(entity.value) + ": " + tokens[2]);
            return;
        }
        if (operation == "load" && tokens.size() == 3) {
            auto loaded = std::make_unique<scene::Scene>(fs::stem(tokens[2]));
            std::string error;
            if (!loaded->load(tokens[2], &error)) {
                log("scene load failed: " + error);
                return;
            }
            std::vector<std::string> errors;
            if (!loaded->validate(&errors)) {
                log("scene load failed validation: " + (errors.empty() ? std::string("unknown error") : errors.front()));
                return;
            }
            scene_ = std::move(loaded);
            current_path_ = tokens[2];
            log("loaded scene: " + scene_->name() + " (" + std::to_string(scene_->entity_count()) + " entities)");
            return;
        }
        if (operation == "save" && tokens.size() <= 3) {
            const std::string path = tokens.size() == 3 ? tokens[2] : current_path_;
            if (path.empty()) {
                log("scene save requires a path for an unsaved scene");
                return;
            }
            const std::string parent = fs::dirname(path);
            if (!parent.empty() && !fs::make_dirs(parent)) {
                log("could not create scene directory: " + parent);
                return;
            }
            std::string error;
            if (!scene_->save(path, &error)) {
                log("scene save failed: " + error);
                return;
            }
            current_path_ = path;
            log("saved scene: " + path);
            return;
        }
        if (operation == "validate" && tokens.size() <= 3) {
            std::vector<std::string> errors;
            if (tokens.size() == 3) {
                scene::Scene candidate(fs::stem(tokens[2]));
                std::string error;
                if (!candidate.load(tokens[2], &error)) {
                    log("scene validation failed: " + error);
                    return;
                }
                candidate.validate(&errors);
            } else {
                scene_->validate(&errors);
            }
            if (errors.empty()) log("scene is valid");
            else for (const auto& error : errors) log("scene error: " + error);
            return;
        }
        log("invalid scene command; use scene help through the dashboard help command");
    }

    void handle(const std::vector<std::string>& tokens) {
        if (tokens[0] == "help" || tokens[0] == "--help") {
            help();
            return;
        }
        if (tokens[0] == "clear") {
            history_.clear();
            return;
        }
        if (tokens[0] == "history") {
            for (const auto& entry : history_) std::cout << entry << '\n';
            return;
        }
        if (tokens[0] == "status") return;
        if (tokens[0] == "scene") {
            scene_command(tokens);
            return;
        }
        if (tokens[0] == "run") {
            if (tokens.size() == 1) {
                log("usage: run <neon command> [arguments]");
                return;
            }
            report(execute(std::vector<std::string>(tokens.begin() + 1, tokens.end())));
            return;
        }
        report(execute(tokens));
    }

    std::unique_ptr<scene::Scene> scene_;
    std::string current_path_;
    std::vector<std::string> history_;
};

} // namespace

int dashboard_command(const std::vector<std::string>& args) {
    bool snapshot = false;
    for (size_t i = 1; i < args.size(); ++i) {
        if (args[i] == "--help" || args[i] == "-h") {
            std::cout << "Usage: neon dashboard [--json]\n"
                         "Open the interactive NEON editor-style terminal dashboard.\n"
                         "--json prints a non-interactive scene and capability snapshot.\n";
            return 0;
        }
        if (args[i] == "--json") snapshot = true;
        else {
            std::cerr << "neon: usage: neon dashboard [--json]\n";
            return 2;
        }
    }
    Dashboard dashboard;
    if (snapshot) {
        dashboard.print_snapshot();
        return 0;
    }
    return dashboard.run();
}

} // namespace neon::cli
