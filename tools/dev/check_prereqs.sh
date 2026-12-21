#!/usr/bin/env bash
# Checks the development machine against plan §1 (Ubuntu 26.04 LTS x64) and prints the exact commands that fix
# anything missing. Exit status: 0 when every required item is present, 1 otherwise.
#
# Usage: tools/dev/check_prereqs.sh

set -uo pipefail

readonly MIN_CMAKE="3.22"          # plan F-02
readonly LLVM_MAJOR="21"           # plan §1.6: Clang/LLVM 21
readonly LLVM_BIN="/usr/lib/llvm-${LLVM_MAJOR}/bin"
readonly MIN_SHADERC="2026.1"      # plan §9.4: older glslc lacks shader extensions ggml's Vulkan backend needs
readonly MIN_PYTHON="3.12"
readonly MIN_VSCODE="1.94.0"       # plan §1.2: needed by the Claude Code extension
readonly MIN_FREE_GB=40            # plan §1.6
readonly PLUGINVAL_VERSION="1.0.4" # plan F-10
readonly CLAP_VALIDATOR_VERSION="0.4.1" # plan F-10
readonly CLAP_VALIDATOR_URL="https://github.com/free-audio/clap-validator/releases/download/${CLAP_VALIDATOR_VERSION}/clap-validator-${CLAP_VALIDATOR_VERSION}-127-g152b982-ubuntu-22.04.zip"

readonly REQUIRED_PACKAGES=(
  build-essential cmake ninja-build git git-lfs pkg-config ccache gdb
  clang clang-format clang-tidy lld llvm
  python3 python3-venv curl wget unzip zip xz-utils jq file shellcheck
  libasound2-dev libcurl4-openssl-dev libfreetype-dev libfontconfig1-dev
  libx11-dev libxcomposite-dev libxcursor-dev libxext-dev libxinerama-dev
  libxrandr-dev libxrender-dev libxi-dev
  libvulkan-dev glslc spirv-headers vulkan-tools mesa-vulkan-drivers
  xvfb xauth libxml2-utils
  fluidsynth fluid-soundfont-gm sox
  gh
)

script_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
readonly repo_root="${script_dir%/tools/dev}"

problems=0
fixes=()

usage() {
  sed -n '2,5p' "${BASH_SOURCE[0]}" | sed 's/^# \{0,1\}//'
}

section() { printf '\n%s\n' "$1"; }
ok() { printf '  ok    %s\n' "$1"; }
note() { printf '  note  %s\n' "$1"; }
fail() {
  printf '  FAIL  %s\n' "$1"
  problems=$((problems + 1))
  if [[ $# -gt 1 ]]; then
    add_fix "$2"
  fi
}

# Adds a fix command once, keeping the order of first appearance.
add_fix() {
  local existing
  for existing in "${fixes[@]}"; do
    [[ "${existing}" == "$1" ]] && return
  done
  fixes+=("$1")
}

# True when version $1 >= version $2 (dotted numeric versions).
version_ge() {
  [[ "$(printf '%s\n%s\n' "$2" "$1" | sort -V | head -n 1)" == "$2" ]]
}

# Prints the first dotted version number found on standard input.
first_version() {
  grep -o -E '[0-9]+(\.[0-9]+)+' | head -n 1
}

check_packages() {
  section "System packages (plan §1.1)"
  local package missing=()
  for package in "${REQUIRED_PACKAGES[@]}"; do
    if [[ "$(dpkg-query -W -f='${Status}' "${package}" 2>/dev/null)" != "install ok installed" ]]; then
      missing+=("${package}")
    fi
  done
  if [[ ${#missing[@]} -eq 0 ]]; then
    ok "all ${#REQUIRED_PACKAGES[@]} packages installed"
  else
    fail "missing packages: ${missing[*]}" "sudo apt update && sudo apt install -y ${missing[*]}"
  fi
}

check_cmake() {
  local version
  if ! version="$(cmake --version 2>/dev/null | first_version)" || [[ -z "${version}" ]]; then
    fail "cmake not found" "sudo apt install -y cmake"
  elif version_ge "${version}" "${MIN_CMAKE}"; then
    ok "cmake ${version}"
  else
    fail "cmake ${version} is older than ${MIN_CMAKE}" "sudo apt install -y cmake"
  fi
}

check_llvm() {
  local tool version
  for tool in clang clang++ llvm-cov llvm-profdata ld.lld; do
    if [[ ! -x "${LLVM_BIN}/${tool}" ]]; then
      fail "${LLVM_BIN}/${tool} missing" "sudo apt install -y clang lld llvm"
    fi
  done
  if [[ -x "${LLVM_BIN}/clang" ]]; then
    version="$("${LLVM_BIN}/clang" --version | first_version)"
    ok "LLVM toolchain ${version} in ${LLVM_BIN} (used by the asan, tsan, coverage and fuzz presets)"
    local runtime
    runtime="$("${LLVM_BIN}/clang" -print-resource-dir)/lib/linux"
    local library
    for library in asan ubsan_standalone tsan fuzzer profile; do
      if ! compgen -G "${runtime}/libclang_rt.${library}-x86_64.a" >/dev/null; then
        fail "Clang runtime libclang_rt.${library} missing in ${runtime}" "sudo apt install -y clang llvm"
      fi
    done
  fi

  local path_clang
  path_clang="$(command -v clang 2>/dev/null || true)"
  if [[ -n "${path_clang}" && "$(readlink -f "${path_clang}")" != "$(readlink -f "${LLVM_BIN}/clang" 2>/dev/null)" ]]; then
    note "'clang' on PATH is ${path_clang}, not Ubuntu's LLVM ${LLVM_MAJOR}; the build names ${LLVM_BIN} explicitly"
  fi

  for tool in clang-format clang-tidy; do
    if ! version="$("${tool}" --version 2>/dev/null | first_version)" || [[ -z "${version}" ]]; then
      fail "${tool} not found" "sudo apt install -y ${tool}"
    elif [[ "${version%%.*}" == "${LLVM_MAJOR}" ]]; then
      ok "${tool} ${version}"
    else
      fail "${tool} ${version} is not major version ${LLVM_MAJOR} (formatting must match CI)" \
        "sudo apt install -y ${tool}"
    fi
  done
}

check_glslc() {
  local version
  if ! version="$(glslc --version 2>/dev/null | head -n 1 | first_version)" || [[ -z "${version}" ]]; then
    fail "glslc not found" "sudo apt install -y glslc"
  elif version_ge "${version}" "${MIN_SHADERC}"; then
    ok "glslc (shaderc ${version})"
  else
    fail "glslc (shaderc ${version}) is older than ${MIN_SHADERC}" "sudo apt install -y glslc"
  fi
}

check_python() {
  local version
  if ! version="$(python3 --version 2>/dev/null | first_version)" || [[ -z "${version}" ]]; then
    fail "python3 not found" "sudo apt install -y python3"
  elif version_ge "${version}" "${MIN_PYTHON}"; then
    ok "python3 ${version}"
  else
    fail "python3 ${version} is older than ${MIN_PYTHON}" "sudo apt install -y python3"
  fi
}

check_git() {
  local version
  version="$(git lfs version 2>/dev/null | first_version)"
  if [[ -n "${version}" ]]; then
    ok "git-lfs ${version}"
  else
    fail "git-lfs not found" "sudo apt install -y git-lfs"
  fi
  if [[ -n "$(git config --global user.name 2>/dev/null)" && -n "$(git config --global user.email 2>/dev/null)" ]]; then
    ok "git user name and email configured"
  else
    fail "git user name or email not configured (plan §1.5)" \
      "git config --global user.name \"<your name>\" && git config --global user.email \"<your email>\""
  fi
  if gh auth status >/dev/null 2>&1; then
    ok "GitHub CLI logged in"
  else
    fail "GitHub CLI not logged in (plan §1.5)" "gh auth login"
  fi
}

check_pluginval() {
  local version
  if ! version="$(pluginval --version 2>/dev/null | first_version)" || [[ -z "${version}" ]]; then
    fail "pluginval not found (plan §1.3)"
    add_fix "mkdir -p ~/.local/bin && curl -L -o /tmp/pluginval.zip https://github.com/Tracktion/pluginval/releases/download/v${PLUGINVAL_VERSION}/pluginval_Linux.zip && unzip -o /tmp/pluginval.zip -d ~/.local/bin && chmod +x ~/.local/bin/pluginval"
  elif [[ "${version}" == "${PLUGINVAL_VERSION}" ]]; then
    ok "pluginval ${version}"
  else
    fail "pluginval ${version} found, plan pins ${PLUGINVAL_VERSION} (plan §1.3)"
    add_fix "curl -L -o /tmp/pluginval.zip https://github.com/Tracktion/pluginval/releases/download/v${PLUGINVAL_VERSION}/pluginval_Linux.zip && unzip -o /tmp/pluginval.zip -d \"\$(dirname \"\$(command -v pluginval)\")\""
  fi
}

check_clap_validator() {
  local version install
  install="rm -rf /tmp/clap-validator && mkdir -p /tmp/clap-validator ~/.local/bin && curl -L -o /tmp/clap-validator/clap-validator.zip ${CLAP_VALIDATOR_URL} && unzip -o /tmp/clap-validator/clap-validator.zip -d /tmp/clap-validator && tar -xzf /tmp/clap-validator/clap-validator-*-ubuntu-22.04.tar.gz -C ~/.local/bin && chmod +x ~/.local/bin/clap-validator"
  if ! version="$(clap-validator --version 2>/dev/null | first_version)" || [[ -z "${version}" ]]; then
    fail "clap-validator not found (plan §1.3)" "${install}"
  elif [[ "${version}" == "${CLAP_VALIDATOR_VERSION}" ]]; then
    ok "clap-validator ${version}"
  else
    fail "clap-validator ${version} found, plan pins ${CLAP_VALIDATOR_VERSION} (plan §1.3)" "${install}"
  fi
}

check_tools() {
  section "Tools and versions (plan §1.2, §1.3, §1.5, §1.6)"
  check_cmake
  check_llvm
  check_glslc
  check_python
  check_git
  check_pluginval
  check_clap_validator
}

check_vulkan() {
  section "Vulkan devices (plan §1.6, §1.7)"
  local summary
  if ! summary="$(vulkaninfo --summary 2>/dev/null)"; then
    fail "vulkaninfo cannot enumerate Vulkan devices" "sudo apt install -y vulkan-tools mesa-vulkan-drivers"
    return
  fi
  local devices
  devices="$(printf '%s\n' "${summary}" | awk -F' = ' '
    /deviceType/ { type = $2; sub(/^PHYSICAL_DEVICE_TYPE_/, "", type) }
    /deviceName/ { printf "%s (%s)\n", $2, tolower(type) }')"
  if [[ -z "${devices}" ]]; then
    fail "no Vulkan device found" "sudo apt install -y mesa-vulkan-drivers"
    return
  fi
  local device
  while IFS= read -r device; do
    ok "${device}"
  done <<<"${devices}"
}

check_disk() {
  section "Disk space (plan §1.6)"
  local free_kb free_gb
  free_kb="$(df -Pk "${repo_root}" | awk 'NR == 2 { print $4 }')"
  free_gb=$((free_kb / 1024 / 1024))
  if [[ ${free_gb} -ge ${MIN_FREE_GB} ]]; then
    ok "${free_gb} GB free on the checkout's file system (at least ${MIN_FREE_GB} GB needed)"
  else
    fail "${free_gb} GB free on the checkout's file system; at least ${MIN_FREE_GB} GB needed for build trees, models and caches"
  fi
}

check_reaper() {
  section "REAPER (plan §1.4)"
  local candidate found=""
  for candidate in "${HOME}/opt/REAPER/reaper" "/opt/REAPER/reaper"; do
    if [[ -x "${candidate}" ]]; then
      found="${candidate}"
      break
    fi
  done
  if [[ -n "${SIDEMAN_REAPER_BIN:-}" ]]; then
    if [[ -x "${SIDEMAN_REAPER_BIN}" ]]; then
      ok "SIDEMAN_REAPER_BIN=${SIDEMAN_REAPER_BIN}"
    else
      fail "SIDEMAN_REAPER_BIN=${SIDEMAN_REAPER_BIN} is not an executable file"
      if [[ -n "${found}" ]]; then
        add_fix "sed -i '/SIDEMAN_REAPER_BIN=/d' ~/.profile && echo 'export SIDEMAN_REAPER_BIN=${found}' >> ~/.profile && . ~/.profile"
      fi
    fi
  elif grep -q -E '^[[:space:]]*export[[:space:]]+SIDEMAN_REAPER_BIN=' "${HOME}/.profile" 2>/dev/null; then
    fail "SIDEMAN_REAPER_BIN is set in ~/.profile but not in this environment" ". ~/.profile   # or log out and back in"
  elif [[ -n "${found}" ]]; then
    fail "SIDEMAN_REAPER_BIN is not set" "echo 'export SIDEMAN_REAPER_BIN=${found}' >> ~/.profile && . ~/.profile"
  else
    fail "SIDEMAN_REAPER_BIN is not set and REAPER was not found in ~/opt/REAPER or /opt/REAPER" \
      "echo 'export SIDEMAN_REAPER_BIN=<path to reaper>' >> ~/.profile && . ~/.profile"
  fi
}

check_editor() {
  section "VS Code and Claude Code (plan §1.2)"
  local version
  if ! version="$(code --version 2>/dev/null | head -n 1 | first_version)" || [[ -z "${version}" ]]; then
    fail "VS Code ('code') not found" "sudo snap install code --classic"
    return
  fi
  if version_ge "${version}" "${MIN_VSCODE}"; then
    ok "VS Code ${version}"
  else
    fail "VS Code ${version} is older than ${MIN_VSCODE}" "sudo snap refresh code"
  fi
  if code --list-extensions 2>/dev/null | grep -q -i -x 'anthropic.claude-code'; then
    ok "Claude Code extension (anthropic.claude-code)"
  else
    fail "Claude Code extension not installed" "code --install-extension anthropic.claude-code"
  fi
  if command -v claude >/dev/null 2>&1; then
    ok "Claude Code CLI $(claude --version 2>/dev/null | first_version)"
  else
    note "Claude Code CLI not installed (optional; the extension has its own copy): curl -fsSL https://claude.ai/install.sh | bash"
  fi
}

report_hardware() {
  section "Hardware (plan §1.7, information only)"
  local cpu ram_gb
  cpu="$(awk -F': ' '/^model name/ { print $2; exit }' /proc/cpuinfo)"
  ram_gb="$(awk '/^MemTotal/ { printf "%d", $2 / 1024 / 1024 + 0.5 }' /proc/meminfo)"
  note "CPU: ${cpu:-unknown} ($(nproc) threads$(grep -q -w avx2 /proc/cpuinfo && printf ', AVX2'))"
  note "RAM: ${ram_gb} GB"
}

main() {
  if [[ $# -gt 0 ]]; then
    case "$1" in
      -h | --help)
        usage
        return 0
        ;;
      *)
        usage >&2
        return 2
        ;;
    esac
  fi

  printf 'Sideman development prerequisites (repository: %s)\n' "${repo_root}"
  check_packages
  check_tools
  check_vulkan
  check_disk
  check_reaper
  check_editor
  report_hardware

  printf '\n'
  if [[ ${problems} -eq 0 ]]; then
    printf 'All prerequisites are met.\n'
    return 0
  fi
  printf '%d problem(s) found.' "${problems}"
  if [[ ${#fixes[@]} -gt 0 ]]; then
    printf ' Run these commands, then check again:\n\n'
    printf '  %s\n' "${fixes[@]}"
  else
    printf '\n'
  fi
  return 1
}

main "$@"
