
#ifndef GNARL_FILE_MANAGER_H_
#define GNARL_FILE_MANAGER_H_

#include <string>
#include <vector>
#include "path_io.h"
#include "input_file.h"

namespace gnarl {

class Error;

std::string read_entire_file(const char* filename, Error* error);
void write_file(const char* filename, std::string_view data, Error* error);

class FileManager final {
public:
    FileManager() = default;

    const InputFile* load_file(PathView path, Error* error);

private:
};

}

#endif // GNARL_FILE_MANAGER_H_
