id: qnx-rpi5-setup-from-signup
title: From myQNX Sign-Up to a Booting Raspberry Pi 5 with QNX 8.0
summary: Create a myQNX account, activate a free non-commercial QNX SDP 8.0 license, install the QNX Software Center and SDK, get the Raspberry Pi 5 Quick Start image, flash it and boot. Every trap we hit along the way is listed with its fix.
categories: Getting Started
tags: beginner
platforms: Raspberry Pi 5
published: YYYY-MM-DD
featured: false
status: draft
authors: <your name>
feedback_link: <your repository>/issues

<!--
Draft notes (remove before publishing):
- Steps marked "TODO: re-run" have not yet been reproduced from a clean state.
- Durations are estimates. Adjust them after the clean re-run.
- Placeholders are written as <like-this>.
-->

# From myQNX Sign-Up to a Booting Raspberry Pi 5 with QNX 8.0

## Overview
Duration: 3:00

Getting QNX 8.0 onto a Raspberry Pi 5 is not hard once you know the path. Finding the
path is the hard part. Most of the time we lost went into the account, the license and
the download, not into QNX itself. This codelab walks the whole path from sign-up to
first boot and lists every trap we hit, with the fix for each one.

### What you'll build

- A myQNX account with a free non-commercial QNX SDP 8.0 license, accepted and deployed.
- The QNX Software Center (QSC) and the QNX SDP 8.0.6 SDK on your computer.
- The QNX Quick Start Target Image for Raspberry Pi 5, written to a microSD card.
- A Raspberry Pi 5 booting QNX 8.0, reachable over SSH.

### What you'll need

- Raspberry Pi 5 with 8 GB of RAM.
- microSD card, 32 GB or larger, Class 10 / UHS-1.
- 5 V / 5 A USB-C power supply (USB-C PD).
- USB keyboard and USB mouse. Bluetooth input is a known issue on this image (QNXE-773).
- Micro-HDMI cable and a monitor.
- A Windows 10/11 or Linux computer. Our SDK install used about 43 GB; the image needs
  about 2.2 GB more to download, plus space to extract it.
- An e-mail address you can receive mail on.

### How to read this codelab

Each step has a short main path, followed by **If … then …** lists. Those lists are the
conditions you may meet on screen. If everything works, skip them. If something fails,
find the message you see in the list, or in the **Troubleshooting index** at the end.

## Create a myQNX account
Duration: 10:00

1. Open the myQNX portal at `qnx.com` and go to the sign-in page.
2. Scroll down to **Register Now**.
3. Fill **Email**, **New Password** and **Verify Password**, then select **Create**.
4. Sign in and complete your profile: name, company, country and job title.

### Which form am I in?

- **If** the page shows login fields at the top, **then** that is the sign-in form, not
  the sign-up form. The sign-up form is further down, under **Register Now**.
- **If** you filled the top fields and got `Invalid email address or password`, **then**
  you tried to sign in to an account that does not exist yet. Nothing was created. Go to
  **Register Now**.

### The e-mail address

- **If** you see `Your login must be a valid email address.`, **then** look for a
  leading or trailing space, a typo, or text the browser autofilled. Type the address by hand.
- **If** the browser offers to autofill the e-mail, **then** decline and type it yourself.

### The password

- **If** you see `Please use only alphanumeric characters for your password.`, **then**
  remove every symbol. The portal accepts only letters and digits (A–Z, a–z, 0–9).
- **If** you use a password manager, **then** check that it does not generate a password
  with symbols for this site.
- **If** you see `Please make sure your passwords match.` but both fields look the same,
  **then** the browser autofill probably wrote a different value into **Verify Password**.
  Clear both fields and type each one by hand.

### The profile

- **If** your account exists but the license request does not go through, **then** check
  your profile. The sign-up form does not ask for profile data, but the license request
  depends on it. Fill in name, company, country and job title.

### Waiting for the account

- **If** you see `Your account is still being processed` with a countdown, **then** wait.
  This is not an error: QNX processes the request on its side, and nothing you do speeds
  it up.
- **If** the countdown ends and the message is still there, **then** reload the page once.
  Do not submit the sign-up form again; retrying in a loop does not help.
- **If** you cannot wait, **then** come back later. We did not measure a typical wait.

Negative
: Keep your password, serial number and license key out of screenshots, notes and public
repositories.

## Activate the non-commercial license
Duration: 10:00

The free license is **QNX SDP 8.0 Non-Commercial Single-User**. Activating it takes two
separate actions in the **License Manager**:

| Action | What it does |
|---|---|
| **Accept** | Records that you accepted the license agreement. |
| **Deploy** | Assigns the license to your e-mail address. |

1. Request the non-commercial license from the QNX Everywhere page
   (`qnx.software/en/developers/get-started/qnx-everywhere`).
2. Open the **License Manager** and find the row titled
   **Software Development Platform 8.0**.
3. Run **Accept** on that license.
4. Run **Deploy** on the same license, assigned to your own e-mail address.
5. Note the serial number and license key. You need them for the download.

Positive
: Accept is not the same as Deploy. If you only accept, the QSC signs in but shows no
products. Do both.

### If the License Manager looks wrong

- **If** the license table is empty, **then** wait and reload. The table is filled by a
  request that runs after the page loads, so it can appear empty at first. In our case it
  stayed empty even though the license existed on the server. An empty table does not
  prove that you have no license.
- **If** you search the table for `SDP 8.0` and find nothing, **then** search for
  `Software Development Platform 8.0`. That is the real title.
- **If** you cannot see **Accept** or **Deploy**, **then** look for an actions menu on
  the license row. The buttons are inside a menu that is hidden until you open it.
- **If** the table never renders, **then** see the appendix **Scripting the license
  portal**. Reading the data directly worked when the page did not.

## Download the QNX Software Center
Duration: 10:00

1. Sign in to myQNX and open the QNX Software Center download for your host
   (Windows `.exe` or Linux `.run`).
2. **If** the portal asks for a serial number and license key, **then** enter the values
   from the License Manager. This is the download gate.
3. Save the installer. Our Linux `.run` file was 104,701,288 bytes.

### If the download fails

- **If** the downloaded file is an HTML page instead of an installer, **then** you hit the
  download gate without passing it. Sign in again and enter the serial number and license
  key when asked.
- **If** you download from a script and use `curl -L` on the gate's POST request,
  **then** the file comes out wrong, because the redirect is followed in the same step.
  Send the POST **without** `-L`, read the `302` response's `Location` header, then
  request that URL **with** `-L`.
- **If** a direct `fusion.qnx.com` link returns `403`, **then** it needs an active myQNX
  session. These links are not public.

## Install the QNX Software Center
Duration: 10:00

### Windows

The Windows installer is an NSIS package. Run it normally, or silently:

```powershell
.\<qnx-setup>.exe /S /D=C:\Users\<you>\qnx
```

**If** you use silent mode, **then** put `/D=` last and do not quote the path.

### Linux

The Linux `.run` file is a **makeself 2.2.0** archive, not an InstallBuilder package.
**If** you pass InstallBuilder options such as `--mode unattended`, **then** they are
ignored and the install fails. Use environment variables instead:

```bash
QNX_INSTALLER_AGREE_TO_EULA=1 QNX_INSTALLER_TARGET="$HOME/qnx" \
QNX_INSTALLER_AUTO_START=0 QNX_INSTALLER_FORCE=1 \
  bash qnx-setup-2.0.4-202501021438-linux.run --target /tmp/qsc_stage
```

The installer includes its own Java 17 runtime, so you do not need Java on the system.

### Optional: the command-line client

The QSC ships a command-line client, `qnxsoftwarecenter_clt`. Its real options are:

```
-list  -listAccessible  -listQuery  -installPackage (or -i)
-installBaseline  -downloadPackage  -destination
-cleanInstall  -unmanaged  -mirrorBaseline
```

- **If** you see `Unknown argument`, **then** check the option against this list.
- **If** `-listQuery` prints only `Operation completed in … ms`, **then** that is normal
  in our experience. Use `-listAccessible` to see what your license can install: it prints
  one `id=version` line per package (about 1,210 lines with our license).
- **If** you run the client in a fresh environment, **then** run `-mirrorBaseline qnx800`
  first. The catalog cache lives in your home directory.

## Install the QNX 8.0 SDK
Duration: 60:00

Start the QSC, sign in with your myQNX account and choose to install a new QNX SDP 8.0
installation. The wizard asks a few questions that matter for the Raspberry Pi 5.

1. **Baseline:** choose `com.qnx.qnx800.patchset806` (SDP 8.0.6). It pulls in the base
   SDP 8.0 as a dependency.
2. **Update policy:** choose **Conservative**.
3. **Target architectures:** check `aarch64le` and `x86_64`. Uncheck the rest.
4. **Allow experimental packages:** turn it on.
5. Start the install. Ours was 235 packages and about 43 GB.

### What the wizard options mean

The update policy texts, taken from the QSC itself:

| Policy | QSC text | On the first install |
|---|---|---|
| Liberal | *Install all updates* | installs all updates |
| Conservative | *Install all updates* | also installs all updates |
| Ultraconservative | *latest security patches and updates will NOT be installed* | installs none |

Conservative is not "minimal". It differs from Liberal only in how later updates are
handled. Ultraconservative is the only option that holds updates back, and QNX does not
recommend it.

- **If** you do not check `aarch64le`, **then** the Raspberry Pi 5 image never appears in
  the package list, with no error. The Raspberry Pi 5 (Cortex-A76) is ARMv8, which is
  `aarch64le`.
- **If** you also check `armle-v7` and `x86`, **then** the install grows a lot for no
  benefit on a Raspberry Pi 5.
- **If** **Allow experimental packages** is off, **then** you cannot install the Raspberry
  Pi 5 Quick Start image, which is marked experimental. Check the setting again in
  **Edit Installation Properties…** after the install.
- **If** the wizard header says `8.0 Build 141`, **then** do not worry. We compared the
  installed package versions with the ones the 8.0.6 patchset requires, and they matched.
  For example, `microkernel.core 2.8.0.00047T202610300907L`.
- **If** some entries show `INACCESSIBLE` in red, such as Ferrocerne SDK or QNX OS for
  Safety, **then** that is expected with a non-commercial license. A red ⛔ on a group
  only means the group contains such entries; it does not block the others.

Positive
: The SDK install does not include any board image. You add the Raspberry Pi 5 image in
the next step.

## Get the Raspberry Pi 5 image
Duration: 30:00

### Option A: from the QSC (recommended)

1. In the QSC, open **Install New Packages**.
2. Go to **Updates → Reference Images**.
3. Select **Quick Start Target Image for RPi5** (about 2.16 GB).
4. Install it. Accept the Wi-Fi driver dependencies the QSC adds.
5. Find the image under your SDK folder. `TODO: re-run` to confirm the exact path
   (we expect `<sdk>/images/rpi5/`).

- **If** you see **SF + MM Demo Image for Raspberry Pi 5** (about 98 MB), **then** do not
  pick it. It is a sensor and multimedia demo that runs on top of the Quick Start image,
  not a full image.
- **If** the dependency list includes a **Wireless Driver for RPi4**, **then** that is
  normal. The Raspberry Pi 5 Wi-Fi driver ships only the kernel part; the user-space tools
  (`dhd_sdio`, `wl_sdio`) come through the RPi 4 package chain. Nothing for the Pi 4 is
  installed by mistake.
- **If** the image is not in the list, **then** check that `aarch64le` and **Allow
  experimental packages** are both on.

### Option B: with the command-line client

Use this if you cannot use the QSC window.

**If** you ask for `com.qnx.qnx800.quickstart.rpi5`, **then** you get a 2,112-byte file.
That package is a meta-package: it only lists other packages. In `-unmanaged` mode the
client does not resolve those dependencies, so request the three parts by name:

```bash
qnxsoftwarecenter_clt -myqnx.user <user> -myqnx.password <password> -unmanaged \
  -downloadPackage com.qnx.qnx800.quickstart.rpi5.0,com.qnx.qnx800.quickstart.rpi5.1,com.qnx.qnx800.quickstart.rpi5.2 \
  -destination <dir>
```

Negative
: This command puts your password in your shell history and in the process list. Run it
only on a machine you control, and clear the history afterwards.

The parts we downloaded:

| Part | Bytes |
|---|---|
| `com.qnx.qnx800.quickstart.rpi5.0` | 1,035,623,232 |
| `com.qnx.qnx800.quickstart.rpi5.1` | 1,039,336,324 |
| `com.qnx.qnx800.quickstart.rpi5.2` | 88,097,884 |
| **Total** | **2,163,057,440** |

Each `.qpkg` is a `tar.xz` archive. Inside are three pieces of one `.tar.gz` file:
`images/rpi5/qnx_sdp8.0_rpi5_quickstart_<date>.tar.gz.0`, `.1` and `.2`. Extract the
packages, join the pieces in order, then extract the result:

```bash
for f in <dir>/*.qpkg; do tar -xJf "$f" -C <work>; done
cd <work>/images/rpi5
cat qnx_sdp8.0_rpi5_quickstart_*.tar.gz.0 \
    qnx_sdp8.0_rpi5_quickstart_*.tar.gz.1 \
    qnx_sdp8.0_rpi5_quickstart_*.tar.gz.2 > quickstart.tar.gz
tar -xzf quickstart.tar.gz
```

On Windows, join the pieces with `copy /b` in Command Prompt, then extract with the
built-in `tar`:

```
copy /b <name>.tar.gz.0 + <name>.tar.gz.1 + <name>.tar.gz.2 quickstart.tar.gz
tar -xzf quickstart.tar.gz
```

`TODO: re-run` to confirm the `.qpkg` file names and the name of the extracted `.img`.

## Flash the microSD card
Duration: 15:00

1. Open Raspberry Pi Imager.
2. Choose **Use custom** and select the `.img` file.
3. Select your microSD card and write the image.
4. Before you eject the card, check it: open the boot partition **read-only**, open
   `config.txt` and confirm it has a `kernel=` line.

- **If** `config.txt` has no `kernel=` line, **then** the write did not produce a QNX boot
  partition. Write the image again.
- **If** you want to edit `config.txt`, **then** do not add `over_voltage` or `arm_freq`.
  Overclocking breaks the serial console (QNXE-421). `force_turbo=1` is the safe option.

`TODO: re-run` the flash on a clean card and record what Imager shows.

## First boot and SSH
Duration: 15:00

1. Insert the card, connect the USB keyboard, USB mouse and monitor.
2. Connect the 5 V / 5 A power supply.
3. Wait for QNX to boot.
4. Connect over SSH from your computer:

```bash
ssh <user>@<pi-address>
```

`TODO: re-run` to record the default user, how to find the Pi's address, and the boot output.

### If the connection fails

- **If** SSH fails with `Corrupted MAC on input`, **then** select a MAC algorithm the
  board accepts:

  ```bash
  ssh -o MACs=hmac-sha2-256 <user>@<pi-address>
  ```

  To make it permanent, add `MACs hmac-sha2-256` to that host's entry in
  `~/.ssh/config`.
- **If** you want to sign in without typing a password, **then** create a key pair on your
  computer with `ssh-keygen` and copy the public key to the Pi.
- **If** your Wi-Fi changes in `wpa_supplicant.conf` on the boot partition are ignored,
  **then** check the file dates. The copy on the boot partition is used only when it is
  newer than the copy already on the system.
- **If** two Raspberry Pi 5 boards on the same network have the same Wi-Fi MAC address
  (QNXE-2016), **then** set a unique `macaddr=` in
  `/etc/wifi/firmware/brcmfmac43455-sdio.raspberrypi,5-model-b.txt` and check it with
  `ifconfig bcm0`.
- **If** `uname -a` reports something unexpected, **then** that is a known issue
  (QNXE-554). Run `use -i /system/bin/qconn` to read the real version information.

## Troubleshooting index
Duration: 2:00

| What you see | Where to look |
|---|---|
| `Invalid email address or password` while registering | Create a myQNX account → Which form am I in? |
| `Your login must be a valid email address.` | Create a myQNX account → The e-mail address |
| `Please use only alphanumeric characters for your password.` | Create a myQNX account → The password |
| `Please make sure your passwords match.` | Create a myQNX account → The password |
| `Your account is still being processed` | Create a myQNX account → Waiting for the account |
| License Manager table is empty | Activate the non-commercial license |
| QSC signs in but shows no products | Activate the non-commercial license (Deploy) |
| Installer download is an HTML page | Download the QNX Software Center |
| `403` on a `fusion.qnx.com` link | Download the QNX Software Center |
| `--mode unattended` does nothing on Linux | Install the QNX Software Center → Linux |
| `Unknown argument` from `qnxsoftwarecenter_clt` | Install the QNX Software Center → command-line client |
| Raspberry Pi 5 image missing from the package list | Install the QNX 8.0 SDK |
| Wizard header says `8.0 Build 141` | Install the QNX 8.0 SDK |
| Red `INACCESSIBLE` entries | Install the QNX 8.0 SDK |
| The image package is 2 KB | Get the Raspberry Pi 5 image → Option B |
| `Corrupted MAC on input` | First boot and SSH |

## Known issues
Duration: 2:00

These are QNX known issues that affect this setup.

| ID | What happens | Workaround |
|---|---|---|
| QNXE-2016 | Several Pi 5 boards share a Wi-Fi MAC address | Set a unique `macaddr=` and check with `ifconfig bcm0` |
| QNXE-421 | Overclocking breaks the GPIO serial console | Do not use `over_voltage` or `arm_freq`; use `force_turbo=1` |
| QNXE-1383 | The Raspberry Pi 5 BSP does not build under WSL | Build on native Windows or Linux |
| QNXE-554 | `uname -a` reports unexpected output | `use -i /system/bin/qconn` |
| QNXE-195 | Momentics needs extra setup for direct SSH to the image | Configure the target in Momentics |
| QNXE-68 | `qconn` runs by default | Expected behavior |
| QNXE-198 | Core dumps in `/data/var/dumper` need root | Use a root shell |
| 3024557 | Stick parity does not work on the PL011 UART | Do not use stick parity with `devc-` drivers |
| QNXE-773 | Bluetooth does not work | Use a USB keyboard and mouse |

## Appendix: scripting the license portal
Duration: 5:00

Use this only if the License Manager page does not render. These are the requests the
page makes behind the scenes. They are **not a documented API** and may change at any
time. All of them need an active myQNX session.

```
GET  /account/dashboard/data.html?id=<WebRegID>      -> the license table data
GET  /account/dashboard/data.html?action=agreement   -> the LicenseID (field "id")
POST /account/dashboard/data.html  action=sign       -> Accept
POST /account/dashboard/data.html  action=add        -> Deploy
POST /account/authenticate.html                      -> download gate (answers 302)
```

- `<WebRegID>` is the value in the dashboard's `WebRegID` element.
- **Accept** sends the serial number, the LicenseID and the requester (your WebRegID).
- **Deploy** sends your e-mail, the serial number, the license type, the dates and the
  requester.
- **If** you use `get_user_products.php` to read your license key, **then** expect
  unreliable results. It lists products deployed *to* you, not the licenses you manage.

Read every value from the portal. Do not hard-code them, and do not commit them.

Negative
: If you store your credentials in a file for a shell script, `export` each variable.
Without `export`, the variables never reach the programs the script starts. Restrict the
file's permissions (`chmod 600`) and keep it out of version control.

## What's next
Duration: 1:00

You now have QNX 8.0 running on a Raspberry Pi 5. From here you can:

- Build your own image from the Raspberry Pi 5 BSP. The BSP produces `ifs-rpi5.bin`,
  which `config.txt` points to with `kernel=ifs-rpi5.bin`.
- Explore the other [QNX codelabs](https://qnx.github.io/codelabs/).
