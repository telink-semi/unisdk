# Unisdk Windows Automated Deployment Script
# This script will automatically configure all necessary environments and tools for Windows systems

# Display title
Write-Host "=========================================" -ForegroundColor Cyan
Write-Host "      Unisdk Windows Automated Script      " -ForegroundColor Cyan
Write-Host "=========================================" -ForegroundColor Cyan

# Set error handling
$ErrorActionPreference = "Stop"

# Create log file
$logFile = "$PSScriptRoot\setup_log.txt"
Start-Transcript -Path $logFile -Append

# Configuration options
$SkipToolUpdates = $true  # Set to $true to skip updating already installed tools to the latest version

# Function: Check and set PowerShell execution policy
function Set-ExecutionPolicyIfNeeded {
    Write-Host "Checking PowerShell execution policy..." -ForegroundColor Yellow
    $currentPolicy = Get-ExecutionPolicy -Scope CurrentUser

    if ($currentPolicy -ne "RemoteSigned" -and $currentPolicy -ne "Unrestricted") {
        Write-Host "Need to modify PowerShell execution policy to allow script execution" -ForegroundColor Yellow
        try {
            Set-ExecutionPolicy -ExecutionPolicy RemoteSigned -Scope CurrentUser -Force
            Write-Host "PowerShell execution policy has been set to RemoteSigned" -ForegroundColor Green
        } catch {
            Write-Host "Failed to set PowerShell execution policy, please run the script as administrator" -ForegroundColor Red
            throw $_
        }
    } else {
        Write-Host "PowerShell execution policy is already correctly configured: $currentPolicy" -ForegroundColor Green
    }
}

# Function: Check if winget is available
function Test-WingetAvailable {
    try {
        winget --version | Out-Null
        # Initialize winget and accept source agreements
        winget source update --accept-source-agreements 2>$null
        return $true
    } catch {
        return $false
    }
}

# Function: Download and install winget
function Install-Winget {
    Write-Host "winget is not installed, attempting to download and install winget..." -ForegroundColor Yellow

    try {
        # Check Windows build version (winget requires Windows 10 1809+)
        $osVersion = [Environment]::OSVersion.Version
        $windowsBuild = $osVersion.Build
        if ($windowsBuild -lt 17763) {
            Write-Host "Windows version too old for winget (build $windowsBuild). Requires Windows 10 1809+ (build 17763)." -ForegroundColor Red
            return $false
        }

        # Check if App Installer is already installed
        $appInstaller = Get-AppxPackage -Name "Microsoft.DesktopAppInstaller" -ErrorAction SilentlyContinue
        if ($appInstaller) {
            Write-Host "Microsoft Desktop App Installer is already installed." -ForegroundColor Green
            # Add winget paths to current process PATH
            $env:PATH += ";$env:USERPROFILE\AppData\Local\Microsoft\WinGet\Links;$env:LOCALAPPDATA\Microsoft\WindowsApps"
            return $true
        }

        # Create temp directory for download
        $tempDir = Join-Path $env:TEMP "winget_install"
        if (-not (Test-Path $tempDir)) {
            New-Item -ItemType Directory -Path $tempDir -Force | Out-Null
        }

        # Get latest winget release info from GitHub API
        $apiUrl = "https://api.github.com/repos/microsoft/winget-cli/releases/latest"
        Write-Host "Fetching latest winget release info..." -ForegroundColor Yellow
        $releaseInfo = Invoke-RestMethod -Uri $apiUrl -UseBasicParsing
        $assets = $releaseInfo.assets

        # Find the .msixbundle asset
        $msixBundle = $assets | Where-Object { $_.name -like "*.msixbundle" -and $_.name -notlike "*.xml*" } | Select-Object -First 1

        if (-not $msixBundle) {
            Write-Host "Could not find winget msixbundle in the latest release." -ForegroundColor Red
            return $false
        }

        $downloadUrl = $msixBundle.browser_download_url
        $outputPath = Join-Path $tempDir $msixBundle.name

        # Also download the license XML if available
        $licenseXml = $assets | Where-Object { $_.name -like "*.xml" -and $_.name -like "*DesktopAppInstaller*" } | Select-Object -First 1
        $licensePath = $null
        if ($licenseXml) {
            $licensePath = Join-Path $tempDir $licenseXml.name
            Write-Host "Downloading license file..." -ForegroundColor Yellow
            Invoke-WebRequest -Uri $licenseXml.browser_download_url -OutFile $licensePath
        }

        # Download the msixbundle
        Write-Host "Downloading winget..." -ForegroundColor Yellow
        Invoke-WebRequest -Uri $downloadUrl -OutFile $outputPath
        Write-Host "Download completed: $(Split-Path $outputPath -Leaf)" -ForegroundColor Green

        # Install the msixbundle
        Write-Host "Installing winget..." -ForegroundColor Yellow
        if ($licensePath) {
            Add-AppxPackage -Path $outputPath -LicensePath $licensePath
        } else {
            Add-AppxPackage -Path $outputPath
        }

        # Refresh winget paths in current process PATH
        $env:PATH += ";$env:USERPROFILE\AppData\Local\Microsoft\WinGet\Links;$env:LOCALAPPDATA\Microsoft\WindowsApps"

        Write-Host "winget installed successfully" -ForegroundColor Green

        # Clean up temp files
        Remove-Item -Path $tempDir -Recurse -Force -ErrorAction SilentlyContinue

        # Verify installation
        return Test-WingetAvailable
    } catch {
        Write-Host "Failed to install winget automatically: $_" -ForegroundColor Red
        return $false
    }
}

# Function: Retry downloading winget from official Microsoft link as fallback
function Install-WingetFallback {
    Write-Host "Trying alternative method to download winget..." -ForegroundColor Yellow

    try {
        $tempDir = Join-Path $env:TEMP "winget_install"
        if (-not (Test-Path $tempDir)) {
            New-Item -ItemType Directory -Path $tempDir -Force | Out-Null
        }

        # Alternative download from Microsoft's official CDN (stable release)
        $altUrl = "https://aka.ms/getwinget"
        $outputPath = Join-Path $tempDir "Microsoft.DesktopAppInstaller.msixbundle"

        Write-Host "Downloading winget from Microsoft CDN..." -ForegroundColor Yellow
        Invoke-WebRequest -Uri $altUrl -OutFile $outputPath

        if (-not (Test-Path $outputPath) -or (Get-Item $outputPath).Length -eq 0) {
            Write-Host "Downloaded file is empty or missing." -ForegroundColor Red
            return $false
        }

        Write-Host "Download completed: $outputPath" -ForegroundColor Green

        # Install
        Write-Host "Installing winget..." -ForegroundColor Yellow
        Add-AppxPackage -Path $outputPath

        # Refresh PATH
        $env:PATH += ";$env:USERPROFILE\AppData\Local\Microsoft\WinGet\Links;$env:LOCALAPPDATA\Microsoft\WindowsApps"

        Write-Host "winget installed successfully" -ForegroundColor Green

        # Clean up
        Remove-Item -Path $tempDir -Recurse -Force -ErrorAction SilentlyContinue

        return Test-WingetAvailable
    } catch {
        Write-Host "Alternative download also failed: $_" -ForegroundColor Red
        return $false
    }
}

# Function: Install or update application (using winget)
function Install-WithWinget {
    param (
        [string]$packageId,
        [string]$appName,
        [bool]$skipUpdate = $false  # New parameter to control whether to skip updates
    )

    Write-Host "Checking $appName..." -ForegroundColor Yellow

    # First check if the tool is already available in PATH
    if (Test-ToolInstalled -toolName $appName.ToLower()) {
        Write-Host "$appName is already installed and available in PATH. Skipping installation." -ForegroundColor Green
        return $true
    }

    try {
        # Use packageId for more reliable checking
        $installed = winget list --id $packageId --exact --accept-source-agreements 2>$null

        # Check if the package is installed by looking for the package ID in the output
        if ($installed -match $packageId) {
            if ($skipUpdate) {
                Write-Host "$appName is already installed. Skipping update as requested." -ForegroundColor Yellow
            } else {
                Write-Host "$appName is already installed, checking for updates..." -ForegroundColor Yellow
                winget upgrade --id $packageId --exact --silent --accept-source-agreements --accept-package-agreements 2>$null
                Write-Host "$appName has been updated to the latest version" -ForegroundColor Green
            }
        } else {
            Write-Host "Installing $appName..." -ForegroundColor Yellow
            winget install --id $packageId --exact --silent --accept-source-agreements --accept-package-agreements
            Write-Host "$appName installation completed" -ForegroundColor Green
        }
        return $true
    } catch {
        Write-Host "Failed to install $appName using winget: $_" -ForegroundColor Red
        return $false
    }
}

# Function: Download file
function Invoke-DownloadFile {
    param (
        [string]$url,
        [string]$outputPath
    )

    Write-Host "Downloading $outputPath..." -ForegroundColor Yellow

    try {
        Invoke-WebRequest -Uri $url -OutFile $outputPath -UseBasicParsing
        Write-Host "Download completed: $outputPath" -ForegroundColor Green
        return $true
    } catch {
        Write-Host "Download failed: $_" -ForegroundColor Red
        return $false
    }
}

# Function: Extract zip file
function Expand-ZipFile {
    param (
        [string]$zipPath,
        [string]$destinationPath
    )

    Write-Host "Extracting $zipPath to $destinationPath..." -ForegroundColor Yellow

    try {
        # Create destination directory
        if (-not (Test-Path $destinationPath)) {
            New-Item -ItemType Directory -Path $destinationPath -Force | Out-Null
        }

        # Use .NET for extraction
        Add-Type -AssemblyName System.IO.Compression.FileSystem
        [System.IO.Compression.ZipFile]::ExtractToDirectory($zipPath, $destinationPath)
        Write-Host "Extraction completed" -ForegroundColor Green
        return $true
    } catch {
        Write-Host "Extraction failed: $_" -ForegroundColor Red
        return $false
    }
}

# Function: Set environment variable
function Set-EnvironmentVariable {
    param (
        [string]$name,
        [string]$value,
        [string]$scope = "User"
    )

    Write-Host "Setting environment variable: $name = $value" -ForegroundColor Yellow

    try {
        [System.Environment]::SetEnvironmentVariable($name, $value, $scope)
        # Also set environment variable for current process to make it immediately effective for subsequent commands in the script
        [System.Environment]::SetEnvironmentVariable($name, $value, "Process")
        Write-Host "Environment variable has been set: $name = $value" -ForegroundColor Green
        return $true
    } catch {
        Write-Host "Failed to set environment variable: $_" -ForegroundColor Red
        return $false
    }
}

# Function: Add directory to PATH environment variable
function Add-ToPath {
    param (
        [string]$pathToAdd,
        [string]$scope = "User"
    )

    Write-Host "Adding $pathToAdd to PATH environment variable..." -ForegroundColor Yellow

    try {
        # Get current PATH
        $currentPath = [System.Environment]::GetEnvironmentVariable("PATH", $scope)

        # Check if path already exists
        if (-not $currentPath.Contains($pathToAdd)) {
            # Add path
            $newPath = "$currentPath;$pathToAdd"
            [System.Environment]::SetEnvironmentVariable("PATH", $newPath, $scope)
            [System.Environment]::SetEnvironmentVariable("PATH", $newPath, "Process")
            Write-Host "Successfully added $pathToAdd to PATH environment variable" -ForegroundColor Green
        } else {
            Write-Host "$pathToAdd is already in PATH environment variable" -ForegroundColor Green
        }
        return $true
    } catch {
        Write-Host "Failed to add to PATH environment variable: $_" -ForegroundColor Red
        return $false
    }
}

# Function: Check if tool is installed
# Function: Check common installation paths for a tool
function Find-ToolPath {
    param (
        [string]$toolName
    )

    Write-Host "Attempting to find $toolName installation path..." -ForegroundColor Yellow

    # Define common paths based on tool name - check both C and D drives
    $possiblePaths = @(
        "C:\Program Files\$toolName\bin",
        "C:\Program Files (x86)\$toolName\bin",
        "D:\Program Files\$toolName\bin",
        "D:\Program Files (x86)\$toolName\bin",
        "$env:USERPROFILE\AppData\Local\Microsoft\WinGet\Links"
    )

    # Only add WindowsApps for non-Python tools (WindowsApps python/python3 are App Execution Aliases, not real Python)
    if ($toolName -ne "python") {
        $possiblePaths += "$env:LOCALAPPDATA\Microsoft\WindowsApps"
    }

    # Add tool-specific paths
    if ($toolName -eq "cmake") {
        $possiblePaths += "C:\Program Files\CMake\bin",
                         "C:\Program Files (x86)\CMake\bin",
                         "D:\Program Files\CMake\bin",
                         "D:\Program Files (x86)\CMake\bin"
    } elseif ($toolName -eq "ninja") {
        $possiblePaths += "C:\Program Files\Ninja",
                         "C:\Program Files (x86)\Ninja",
                         "D:\Program Files\Ninja",
                         "D:\Program Files (x86)\Ninja"
    } elseif ($toolName -eq "python") {
        # Python installed via official installer (winget or manual)
        $possiblePaths += "$env:LOCALAPPDATA\Programs\Python\Python312\",
                         "$env:LOCALAPPDATA\Programs\Python\Python312\Scripts\"
    }

    # Remove duplicates
    $possiblePaths = $possiblePaths | Select-Object -Unique

    foreach ($path in $possiblePaths) {
        Write-Host "Checking path: $path" -ForegroundColor Yellow

        if (Test-Path $path) {
            # Look for executable files matching the tool name
            $executablePattern = "$toolName*.exe"
            $executables = Get-ChildItem -Path $path -Name $executablePattern -ErrorAction SilentlyContinue

            if ($executables.Count -gt 0) {
                Write-Host "Found $toolName executables: $executables" -ForegroundColor Yellow

                # Add to current process PATH
                $env:PATH += ";$path"
                Write-Host "Added $path to current process PATH" -ForegroundColor Green

                # Also add to user PATH for future sessions
                $null = Add-ToPath -pathToAdd $path -scope "User"

                # Test again with the updated PATH
                try {
                    Write-Host "Testing $toolName again..." -ForegroundColor Yellow
                    $output = & $toolName --version 2>&1
                    Write-Host "$toolName is now available: $output" -ForegroundColor Green
                    return $true
                } catch {
                    Write-Host "Direct call still fails, trying with full path..." -ForegroundColor Yellow

                    # Try with full path to each executable
                    foreach ($exe in $executables) {
                        $fullPath = Join-Path $path $exe
                        try {
                            $output = & $fullPath --version 2>&1
                            Write-Host "$toolName is available at full path: $output" -ForegroundColor Green

                            # Set an alias for convenience
                            Set-Alias -Name $toolName -Value $fullPath -Scope Global
                            Write-Host "Created alias '$toolName' for $fullPath" -ForegroundColor Green
                            return $true
                        } catch {
                            Write-Host "Failed with $fullPath" -ForegroundColor Yellow
                            continue
                        }
                    }
                }
            } else {
                Write-Host "No $toolName executables found in $path" -ForegroundColor Yellow
            }
        } else {
            Write-Host "Path does not exist: $path" -ForegroundColor Yellow
        }
    }

    return $false
}

# Function: Test if a tool is installed and available in PATH
function Test-ToolInstalled {
    param (
        [string]$toolName
    )

    try {
        # Try running tool version command
        $output = & $toolName --version 2>&1
        Write-Host "$toolName is installed: $output" -ForegroundColor Green
        return $true
    } catch {
        # Try to find the tool in common installation paths
        return Find-ToolPath -toolName $toolName
    }
}

# The Python the SDK's .venv is made with. An exported SDK's scripts/tlkpkg
# are compiled .pyc, which only load on the Python minor version that made
# them - their stubs name it (scripts/tlkpkg/sdk/sdk_export.py STUB_TEMPLATE),
# and the venv must be exactly that version. An SRC runs on any 3.10+ and
# prefers $DefaultPythonVersion.
$DefaultPythonVersion = "3.12"

# Function: {Version, Exact} - the Python version this SDK needs
function Get-SdkPythonVersion {
    param (
        [string]$unisdkRoot
    )

    $stub = Join-Path $unisdkRoot "scripts\tlkpkg\list_installed.py"
    if (Test-Path $stub) {
        $text = Get-Content -Raw $stub
        if ($text -match "Generated by pack_sdk\.py" -and $text -match "needs Python (\d+\.\d+),") {
            return @{ Version = $Matches[1]; Exact = $true }
        }
    }
    return @{ Version = $DefaultPythonVersion; Exact = $false }
}

# Function: "X.Y" of the interpreter @{Exe; Args}, or $null if it can't be run
function Get-PythonVersion {
    param (
        [hashtable]$python
    )

    try {
        $pyArgs = $python.Args
        $out = & $python.Exe @pyArgs -c "import sys; print('%d.%d' % sys.version_info[:2])" 2>$null
        if ($LASTEXITCODE -eq 0 -and $out) { return "$out".Trim() }
    } catch {
        # not installed / not runnable
    }
    return $null
}

# Function: An installed interpreter @{Exe; Args} of the needed version, or $null.
# The py launcher first: "python" on PATH is whichever Python was installed last.
function Find-SdkPython {
    param (
        [hashtable]$need
    )

    $nodot = $need.Version -replace "\.", ""
    $candidates = @(
        @{ Exe = "py"; Args = @("-$($need.Version)") },
        @{ Exe = "$env:LOCALAPPDATA\Programs\Python\Python$nodot\python.exe"; Args = @() },
        @{ Exe = "C:\Program Files\Python$nodot\python.exe"; Args = @() }
    )
    if (-not $need.Exact) {
        $candidates += @{ Exe = "python"; Args = @() }
    }
    foreach ($python in $candidates) {
        $version = Get-PythonVersion $python
        if (-not $version) { continue }
        if ($version -eq $need.Version -or (-not $need.Exact -and [version]$version -ge [version]"3.10")) {
            return $python
        }
    }
    return $null
}

# Function: Path of uv, or $null
function Find-Uv {
    $candidates = @(
        "uv",
        "$env:USERPROFILE\.local\bin\uv.exe",
        "$env:USERPROFILE\.cargo\bin\uv.exe",
        "$env:LOCALAPPDATA\Microsoft\WinGet\Links\uv.exe"
    )
    foreach ($uv in $candidates) {
        try {
            & $uv --version 2>$null | Out-Null
            if ($LASTEXITCODE -eq 0) { return $uv }
        } catch {
            # not here
        }
    }
    return $null
}

# Function: Install uv (https://docs.astral.sh/uv/) if missing - it downloads
# a standalone build of any Python version, so the venv gets the version the
# SDK needs whatever Python the system has. Returns its path, or $null.
function Install-Uv {
    $uv = Find-Uv
    if ($uv) { return $uv }

    Write-Host "Installing uv to provide the Python version the SDK needs..." -ForegroundColor Yellow
    try {
        winget install --id astral-sh.uv --exact --silent --accept-source-agreements --accept-package-agreements
    } catch {
        Write-Host "winget could not install uv: $_" -ForegroundColor Yellow
    }
    $uv = Find-Uv
    if ($uv) { return $uv }

    try {
        powershell -NoProfile -ExecutionPolicy Bypass -Command "irm https://astral.sh/uv/install.ps1 | iex"
    } catch {
        Write-Host "The uv installer failed: $_" -ForegroundColor Red
    }
    return Find-Uv
}

# Function: Create Python virtual environment with the Python the SDK needs
# ($need from Get-SdkPythonVersion) - recreating one made with another version
function New-PythonVirtualEnvironment {
    param (
        [string]$envPath,
        [hashtable]$need
    )

    $needText = if ($need.Exact) { "Python $($need.Version)" } else { "Python 3.10+" }
    Write-Host "Creating Python virtual environment ($needText): $envPath" -ForegroundColor Yellow

    try {
        $venvPython = @{ Exe = (Join-Path $envPath "Scripts\python.exe"); Args = @() }
        if (Test-Path $envPath) {
            $have = Get-PythonVersion $venvPython
            if ($have -and (-not $need.Exact -or $have -eq $need.Version)) {
                Write-Host "Virtual environment already exists (Python $have), skipping creation" -ForegroundColor Green
                return $true
            }
            $haveText = if ($have) { "Python $have" } else { "broken" }
            Write-Host "Existing virtual environment is $haveText, the SDK needs $needText - recreating it" -ForegroundColor Yellow
            Remove-Item -Recurse -Force $envPath
        }

        $python = Find-SdkPython $need
        if ($python) {
            $pyArgs = $python.Args
            Write-Host "Using $($python.Exe) $pyArgs" -ForegroundColor Yellow
            & $python.Exe @pyArgs -m venv $envPath
        } else {
            Write-Host "$needText is not installed - creating the virtual environment with uv" -ForegroundColor Yellow
            $uv = Install-Uv
            if (-not $uv) {
                Write-Host "Failed to create Python virtual environment: neither $needText nor uv is available" -ForegroundColor Red
                return $false
            }
            # --seed: pip in the venv, which the VS Code extension and Install-PythonDependencies use
            & $uv venv --seed --python $need.Version $envPath
        }

        # Verify the virtual environment was actually created with the right Python
        $have = Get-PythonVersion $venvPython
        if (-not $have -or ($need.Exact -and $have -ne $need.Version)) {
            Write-Host "Failed to create Python virtual environment: expected $needText, got $(if ($have) { "Python $have" } else { 'nothing' })" -ForegroundColor Red
            return $false
        }
        Write-Host "Python virtual environment created successfully: $envPath (Python $have)" -ForegroundColor Green
        return $true
    } catch {
        Write-Host "Failed to create Python virtual environment: $_" -ForegroundColor Red
        Write-Host "(If it's in use, close terminals/VS Code windows that activated it and run this script again)" -ForegroundColor Yellow
        return $false
    }
}

# Function: Activate Python virtual environment and install dependencies
function Install-PythonDependencies {
    param (
        [string]$envPath,
        [string]$requirementsPath
    )

    Write-Host "Activating Python virtual environment and installing dependencies..." -ForegroundColor Yellow

    try {
        # Get activation script path
        $activateScript = Join-Path $envPath "Scripts\Activate.ps1"

        # Activate virtual environment
        . $activateScript

        # Upgrade pip
        Write-Host "Upgrading pip..." -ForegroundColor Yellow
        python -m pip install --upgrade pip

        # Install dependencies
        if (Test-Path $requirementsPath) {
            Write-Host "Installing dependencies: $requirementsPath" -ForegroundColor Yellow
            pip install -r $requirementsPath
            Write-Host "Python dependencies installation completed" -ForegroundColor Green
        } else {
            Write-Host "Warning: Could not find requirements.txt file: $requirementsPath" -ForegroundColor Yellow
        }

        # Verify west installation
        try {
            $westVersion = west --version 2>&1
            Write-Host "West is installed: $westVersion" -ForegroundColor Green
        } catch {
            Write-Host "West is not installed, installing..." -ForegroundColor Yellow
            pip install west
        }

        return $true
    } catch {
        Write-Host "Failed to install Python dependencies: $_" -ForegroundColor Red
        return $false
    }
}

# Function: Initialize west workspace
function Initialize-WestWorkspace {
    param (
        [string]$workspacePath
    )

    Write-Host "Initializing west workspace: $workspacePath" -ForegroundColor Yellow

    try {
        # Switch to workspace directory
        Set-Location $workspacePath

        # Initialize west workspace
        west init -l
        Write-Host "West workspace initialization completed" -ForegroundColor Green
        return $true
    } catch {
        Write-Host "Failed to initialize west workspace: $_" -ForegroundColor Red
        Write-Host "Note: This may need to be done manually, or the current directory may not be the correct west workspace" -ForegroundColor Yellow
        return $false
    }
}



# Main function
function Main {
    try {
        # Get the directory where the script is located
        $unisdkRoot = Split-Path -Parent $PSScriptRoot
        Write-Host "Unisdk root directory: $unisdkRoot" -ForegroundColor Blue

        # The Python version the SDK's .venv needs - also the one winget installs
        $sdkPython = Get-SdkPythonVersion -unisdkRoot $unisdkRoot
        if ($sdkPython.Exact) {
            Write-Host "This SDK's scripts are compiled for Python $($sdkPython.Version)" -ForegroundColor Blue
        }

        # Set PowerShell execution policy
        Set-ExecutionPolicyIfNeeded

        # Call set_telink_base.ps1 to set TELINK_BASE environment variable
        Set-EnvironmentVariable -name "TELINK_BASE" -value $unisdkRoot -scope "User"

        # Check if winget is available
        $wingetAvailable = Test-WingetAvailable

        if ($wingetAvailable) {
            Write-Host "winget is available, using winget to install tools" -ForegroundColor Green

            # Install necessary tools
            Install-WithWinget -packageId "Kitware.CMake" -appName "CMake" -skipUpdate $SkipToolUpdates
            Install-WithWinget -packageId "Ninja-build.Ninja" -appName "Ninja" -skipUpdate $SkipToolUpdates
            Install-WithWinget -packageId "Python.Python.$($sdkPython.Version)" -appName "Python" -skipUpdate $SkipToolUpdates
            Install-WithWinget -packageId "Git.Git" -appName "Git" -skipUpdate $SkipToolUpdates
        } else {
            Write-Host "Warning: winget is not available, attempting to download and install winget automatically..." -ForegroundColor Yellow

            # Try primary installation method (GitHub API)
            $wingetInstalled = Install-Winget

            # Try fallback method if primary fails
            if (-not $wingetInstalled) {
                $wingetInstalled = Install-WingetFallback
            }

            if ($wingetInstalled) {
                Write-Host "winget has been successfully installed and is ready to use" -ForegroundColor Green

                # Install necessary tools using winget
                Install-WithWinget -packageId "Kitware.CMake" -appName "CMake" -skipUpdate $SkipToolUpdates
                Install-WithWinget -packageId "Ninja-build.Ninja" -appName "Ninja" -skipUpdate $SkipToolUpdates
                Install-WithWinget -packageId "Python.Python.$($sdkPython.Version)" -appName "Python" -skipUpdate $SkipToolUpdates
                Install-WithWinget -packageId "Git.Git" -appName "Git" -skipUpdate $SkipToolUpdates
            } else {
                Write-Host "Warning: Failed to automatically install winget" -ForegroundColor Red
                Write-Host "Please download and install winget from the following link:" -ForegroundColor Yellow
                Write-Host "https://github.com/microsoft/winget-cli/releases" -ForegroundColor Cyan
                Write-Host "or download and install required tools from the following links:" -ForegroundColor Yellow
                Write-Host "1. CMake: https://cmake.org/download/" -ForegroundColor Cyan
                Write-Host "2. Ninja: https://github.com/ninja-build/ninja/releases" -ForegroundColor Cyan
                Write-Host "3. Python: https://www.python.org/downloads/" -ForegroundColor Cyan
                Write-Host "4. Git: https://git-scm.com/downloads" -ForegroundColor Cyan

                Read-Host "Press Enter to continue after installation..."
            }
        }

        # Verify tool installation success
        $cmakeInstalled = Test-ToolInstalled -toolName "cmake"
        $ninjaInstalled = Test-ToolInstalled -toolName "ninja"
        $pythonInstalled = Test-ToolInstalled -toolName "python"
        $gitInstalled = Test-ToolInstalled -toolName "git"

        # Create Python virtual environment
        $venvPath = Join-Path $unisdkRoot ".venv"
        $venvCreated = New-PythonVirtualEnvironment -envPath $venvPath -need $sdkPython

        # Install Python dependencies
        $requirementsPath = Join-Path $unisdkRoot "requirements.txt"
        if ($venvCreated) {
            Install-PythonDependencies -envPath $venvPath -requirementsPath $requirementsPath
        }

        # Initialize west workspace
        Initialize-WestWorkspace -workspacePath $unisdkRoot

        # Display completion message
        Write-Host "=========================================" -ForegroundColor Green
        Write-Host "      Unisdk Environment Setup Complete!  " -ForegroundColor Green
        Write-Host "=========================================" -ForegroundColor Green
        Write-Host "The following configurations have been completed:"
        Write-Host "- CMake: $cmakeInstalled" -ForegroundColor $(if($cmakeInstalled){"Green"}else{"Red"})
        Write-Host "- Ninja: $ninjaInstalled" -ForegroundColor $(if($ninjaInstalled){"Green"}else{"Red"})
        Write-Host "- Python: $pythonInstalled" -ForegroundColor $(if($pythonInstalled){"Green"}else{"Red"})
        Write-Host "- Git: $gitInstalled" -ForegroundColor $(if($gitInstalled){"Green"}else{"Red"})
        Write-Host "- Python virtual environment: $venvPath"
        Write-Host "- West workspace initialized"
        Write-Host ""
        Write-Host "Next steps:"
        Write-Host "1. Open a new PowerShell window to apply environment variable changes" -ForegroundColor Yellow
        Write-Host "2. Activate virtual environment using: $venvPath\Scripts\Activate.ps1" -ForegroundColor Yellow
        Write-Host "3. Run west tl-build to start building projects (toolchain will be checked and downloaded automatically)" -ForegroundColor Yellow

        return $true
    } catch {
        Write-Host "Error during configuration: $_" -ForegroundColor Red
        return $false
    } finally {
        Stop-Transcript
        Write-Host "Log has been saved to: $logFile" -ForegroundColor Cyan
    }
}

# Run main function
Main
