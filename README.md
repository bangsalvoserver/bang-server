# bang-server

**Repository:** [bangsalvoserver/bang-server](https://github.com/bangsalvoserver/bang-server)  
**Language:** C++23  
**Visibility:** Public

## Overview

This is the backend server for [bang.salvoserver.it](https://bang.salvoserver.it), an online implementation of the game **Bang!** with all expansions. The server is written in modern C++ (C++23) with a focus on minimal dependencies and high performance.

## Features

- Online multiplayer game server for **Bang!** with all expansions
- Written in modern C++23
- Minimal external dependencies:
  - [libuv](https://github.com/libuv/libuv)
  - [uWebSockets](https://github.com/uNetworking/uWebSockets)
  - [cxxopts](https://github.com/jarro2783/cxxopts)
  - [rapidjson](https://rapidjson.org)
  - [libpng](http://www.libpng.org/pub/png/libpng.html)
- Some build steps require Python 3 with additional packages
- Designed for performance and scalability

## Getting Started

### Prerequisites

- Modern C++ compiler with C++23 support (CI builds with GCC 14)
- System dependencies (must be installed):
  - libuv
  - cxxopts
  - SQLite3
  - libpng
- Vendored under `external/` (no installation needed): uWebSockets, rapidjson, reflect
- Python 3 (for build/installation scripts)
  - [PyYAML](https://pyyaml.org/)
- [CMake](https://cmake.org/) (for building the project)

### Installation

1. Clone this repository:
    ```sh
    git clone https://github.com/bangsalvoserver/bang-server.git
    cd bang-server
    ```

2. Install the required system dependencies (refer to each library's documentation for installation). On Debian/Ubuntu: `sudo apt install libcxxopts-dev libuv1-dev libsqlite3-dev libpng-dev`.

    - **Note:** [uWebSockets](https://github.com/uNetworking/uWebSockets) requires [libuv](https://github.com/libuv/libuv) to be installed on your system.

3. Ensure Python 3 is installed, then install Python dependencies:
    ```sh
    pip install pyyaml
    ```

4. Build the server using CMake:
    ```sh
    mkdir build
    cd build
    cmake ..
    make
    ```

   The resulting binary (`bangserver`) will be placed in the `build` directory.

### Usage

The server reads host and lobby settings from a JSON configuration file. Start it with `--config` (`-c`); `--interval` (`-i`) sets how often, in seconds, the file is checked for changes (default: 0, which disables periodic checks).

```text
Usage: bangserver [OPTIONS]

  -c, --config <file>       JSON server configuration
  -i, --interval <seconds>  Configuration reload check interval in seconds (default: 0, disabled)
  -h, --help                Print this help message and exit
```

The JSON file can set the network, manager, logging, database, and game-library options. Missing fields use their defaults. For example:

```json
{
  "logging_level": "status",
  "manager": {
    "propic_size": 512,
    "bot_names": ["Alice", "Bob"],
    "bot_propics": ["bot_propics/alice.png", "bot_propics/bob.png"],
    "disable_pings": false,
    "enable_cheats": false
  },
  "tracking_file": "tracking.sqlite",
  "loader": {
    "games_lib_path": ".",
    "games_db_file": "games.sqlite"
  },
  "net": {
    "port": 47654,
    "reuse_addr": false
  }
}
```

Avatar image paths are relative to the configuration file. When `--interval` is greater than 0, changes to the JSON are checked at that interval; changing an image file alone does not trigger a reload. Network settings such as port and TLS are applied at startup, so restart the server to apply changes to those settings.

**Example:**
```sh
./bangserver --config server.json
```

## Contributing

Contributions are welcome! Please open an issue or submit a pull request for any proposed changes.

Consult the documentation:

- [Module documentation - bang-server](https://github.com/bangsalvoserver/docs/blob/master/bang-server-module-documentation.md)
- [Module documentation - bangweb (frontend)](https://github.com/bangsalvoserver/docs/blob/master/bangweb-frontend-documentation.md)
- [Practical examples: how to create a new card in bang-server](https://github.com/bangsalvoserver/docs/blob/master/card-creation-examples.md)
- [Practical example: adding an entire expansion](https://github.com/bangsalvoserver/docs/blob/master/adding-an-expansion.md)

## Community

For questions or support, please open an issue in this repository or join our [Discord server](https://discord.gg/jhQS6ATkgU).

## Disclaimer

This project is an independent, fan-made implementation of the game **Bang!**  
All rights to the original game, its rules, names, and artwork are property of **dV Giochi**.  
We do **not** claim any rights to the game or its intellectual property.
