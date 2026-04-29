# WSL2 GPU Setup Guide for LumineEngine

This guide will help you set up WSL2 with GPU support on Windows for testing the LumineEngine rendering engine on Ubuntu with your AMD Radeon RX 9070 XT.

## Prerequisites

- Windows 10 version 21H2 or higher, or Windows 11
- AMD Radeon RX 9070 XT with latest drivers installed on Windows
- AMD Threadripper CPU
- At least 8GB RAM (16GB+ recommended)
- Administrator access

## Step 1: Enable WSL2

### 1.1 Open PowerShell as Administrator

Right-click Start menu → Windows Terminal (Admin) or PowerShell (Admin)

### 1.2 Install WSL2

```powershell
# Enable WSL and Virtual Machine Platform
wsl --install

# If already installed, update to latest version
wsl --update
```

### 1.3 Restart your computer

After restart, WSL2 will complete installation.

### 1.4 Install Ubuntu

```powershell
# Install Ubuntu (latest LTS)
wsl --install -d Ubuntu

# Or install specific version
wsl --install -d Ubuntu-22.04
```

### 1.5 Set up Ubuntu user

When Ubuntu launches for the first time, create a username and password.

### 1.6 Verify WSL2 is being used

```powershell
wsl --list --verbose
```

Should show VERSION 2. If it shows 1, convert it:

```powershell
wsl --set-version Ubuntu 2
```

## Step 2: Install AMD GPU Drivers in Windows

Ensure you have the latest AMD Adrenalin drivers installed on Windows:

1. Download from: https://www.amd.com/en/support
2. Select: Radeon RX 9070 XT
3. Install latest driver package
4. Restart if prompted

## Step 3: Configure WSL2 for GPU Access

### 3.1 Update WSL2 to latest version

In PowerShell (Admin):

```powershell
wsl --update
wsl --shutdown
```

### 3.2 Configure WSL2 settings (optional but recommended)

Create or edit `C:\Users\<YourUsername>\.wslconfig`:

```ini
[wsl2]
# Limit memory (adjust based on your RAM)
memory=8GB

# Limit CPU cores (adjust based on your CPU)
processors=8

# Enable GPU
# This is enabled by default, but explicit configuration
```

Save and restart WSL:

```powershell
wsl --shutdown
wsl
```

## Step 4: Set Up Ubuntu in WSL2

Launch Ubuntu from Start menu or run `wsl` in PowerShell.

### 4.1 Update Ubuntu

```bash
sudo apt update && sudo apt upgrade -y
```

### 4.2 Install build essentials

```bash
sudo apt install -y build-essential git cmake pkg-config \
    libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev \
    libxi-dev libgl1-mesa-dev libglu1-mesa-dev
```

### 4.3 Install Mesa drivers for OpenGL/Vulkan

```bash
# Install Mesa OpenGL
sudo apt install -y mesa-utils

# Install Vulkan support
sudo apt install -y vulkan-tools libvulkan1 mesa-vulkan-drivers

# For development
sudo apt install -y libvulkan-dev
```

### 4.4 Verify GPU Access

Check if GPU is accessible:

```bash
# Check OpenGL
glxinfo | grep "OpenGL renderer"

# Check Vulkan
vulkaninfo | grep "deviceName"

# Alternative Vulkan check
vkcube
```

You should see your AMD Radeon RX 9070 XT listed.

**Note for AMD on WSL2:**
- WSL2 uses DirectX 12 → OpenGL/Vulkan translation layer (Mesa D3D12)
- This provides good compatibility but may have some performance overhead
- AMD support via D3D12 backend is continuously improving

## Step 5: Set Up LumineEngine

### 5.1 Access your Windows files from WSL

Your C: drive is mounted at `/mnt/c/`:

```bash
cd /mnt/c/Develop/Personal/LumineEngine
```

**Important:** For better performance, consider copying the project to WSL's native filesystem:

```bash
# Copy project to WSL home directory
cp -r /mnt/c/Develop/Personal/LumineEngine ~/LumineEngine
cd ~/LumineEngine
```

### 5.2 Build the engine

```bash
# Create build directory
mkdir -p build
cd build

# Configure with CMake (adjust based on your build system)
cmake ..

# Build
make -j$(nproc)
```

### 5.3 Run the engine

```bash
# From build directory
./LumineEngine

# Or with specific arguments
./LumineEngine --your-args-here
```

## Step 6: Testing and Verification

### 6.1 Check GPU utilization

In Windows, use AMD Software or Task Manager to monitor GPU usage while running in WSL.

### 6.2 OpenGL/Vulkan information

```bash
# Detailed OpenGL info
glxinfo -B

# Detailed Vulkan info
vulkaninfo --summary
```

### 6.3 Test graphics APIs

Create a simple test to verify GPU acceleration:

```bash
# OpenGL test
glxgears

# Vulkan test
vkcube
```

## Troubleshooting

### GPU not detected

1. Ensure WSL2 is updated: `wsl --update`
2. Ensure Windows AMD drivers are latest
3. Restart WSL: `wsl --shutdown` then `wsl`
4. Check Windows version supports GPU passthrough (21H2+)

### Poor performance

1. Move project from `/mnt/c/` to WSL filesystem (`~/`)
2. Check CPU/memory limits in `.wslconfig`
3. Monitor GPU usage in Windows Task Manager

### Build errors

1. Ensure all dependencies are installed
2. Check CMake configuration for Linux-specific paths
3. Verify library versions match requirements

### Display/windowing issues

WSL2 now supports GUI applications (WSLg):

```bash
# Ensure WSLg is working
echo $DISPLAY
# Should show something like :0

# Test with a simple GUI app
sudo apt install -y x11-apps
xeyes
```

### Vulkan not working

```bash
# Reinstall Vulkan components
sudo apt install --reinstall vulkan-tools libvulkan1 mesa-vulkan-drivers

# Check for errors
vulkaninfo
```

## Performance Considerations

- **File I/O:** Use WSL filesystem (`~/`) instead of Windows mounts (`/mnt/c/`) for 5-10x better I/O
- **Memory:** WSL2 dynamically allocates memory; set limits if needed
- **GPU Translation:** Some overhead from D3D12→OpenGL/Vulkan translation
- **Not for benchmarking:** Use native Linux or dual boot for accurate performance testing

## Development Workflow

### Recommended setup:

1. **Code editing:** Use VS Code with WSL Remote extension
   ```powershell
   # From Windows, in your project directory
   code .
   ```

2. **Building:** Inside WSL terminal
3. **Testing:** Run in WSL with GPU acceleration
4. **Debugging:** Use VS Code Remote debugging or gdb in WSL

### VS Code setup:

```powershell
# Install VS Code WSL extension
code --install-extension ms-vscode-remote.remote-wsl
```

Then from WSL:
```bash
cd ~/LumineEngine
code .
```

## Additional Resources

- WSL2 GPU Documentation: https://learn.microsoft.com/en-us/windows/wsl/tutorials/gpu-compute
- Mesa D3D12 driver: https://devblogs.microsoft.com/directx/directx-heart-linux/
- WSLg (GUI apps): https://github.com/microsoft/wslg

## Next Steps

1. Complete WSL2 setup following steps above
2. Build and test LumineEngine in Ubuntu
3. Verify GPU acceleration is working
4. Develop and test Linux-specific features
5. For production/performance testing, consider dual boot setup

## Quick Reference Commands

```bash
# Windows PowerShell
wsl --update              # Update WSL
wsl --shutdown            # Restart WSL
wsl --list --verbose      # List installed distros
wsl --set-default Ubuntu  # Set default distro

# Inside WSL
glxinfo | grep "OpenGL"   # Check OpenGL
vulkaninfo --summary      # Check Vulkan
nvidia-smi                # Won't work (AMD GPU)
watch -n 1 'sensors'      # Monitor temps (if lm-sensors installed)
```

## Notes Specific to AMD RX 9070 XT

- AMD GPUs use Mesa RADV driver for Vulkan in WSL2
- DirectX 12 backend provides the GPU acceleration
- Ray tracing support depends on Mesa version and D3D12 backend capabilities
- For cutting-edge features, you may need newer Mesa versions:

```bash
# Add kisak-mesa PPA for newer Mesa (Ubuntu)
sudo add-apt-repository ppa:kisak/kisak-mesa
sudo apt update
sudo apt upgrade
```

---

*Last updated: 2026-01-25*
*For LumineEngine on Windows 11/WSL2 with AMD Threadripper + RX 9070 XT*
