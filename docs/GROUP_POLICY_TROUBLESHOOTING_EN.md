# Group Policy Troubleshooting Guide

## Problem: "Failure, denied by group policy" when logging in

If you cannot log in to an imported user account and receive an error message stating that the login is "denied by group policy," it means Windows is preventing the login due to security restrictions.

## Automatic Solution (Already Attempted by OpenWizz)

OpenWizz automatically attempts to:
1. ? Enable the account if it was disabled
2. ? Unlock the account if it was locked
3. ? Grant "Log on locally" right
4. ? Configure profile permissions
5. ? **NEW**: Force permissions on critical files (NTUSER.DAT, etc.)
   - **Applies the "Trinity" of permissions**: User + SYSTEM + Administrators
   - **Specifically on NTUSER.DAT** so SYSTEM can load group policy
   - Disables inheritance and forces ACLs directly on hidden/system files

## Manual Solutions

### Method 1: Using Local Group Policy Editor

1. **Open Group Policy Editor**
   - Press `Win + R`
   - Type `gpedit.msc` and press Enter
   - If you get a "Not found" error, you're using Windows Home (skip to Method 2)

2. **Grant logon right**
   - Navigate to: `Computer Configuration > Windows Settings > Security Settings > Local Policies > User Rights Assignment`
   - Double-click **"Allow log on locally"**
   - Click "Add User or Group"
   - Type the username and click "OK"
   - Click "Apply" then "OK"

3. **Check logon restrictions**
   - In the same folder, check **"Deny log on locally"**
   - If your user is listed there, REMOVE IT

4. **Restart the computer**

### Method 2: Using Local Security Policy Console

1. **Open security console**
   - Press `Win + R`
   - Type `secpol.msc` and press Enter

2. **Configure rights**
   - Go to: `Local Policies > User Rights Assignment`
   - Double-click **"Allow log on locally"**
   - Add your user
   - Verify the user is NOT in "Deny log on locally"

3. **Restart the computer**

### Method 3: Using Computer Management

1. **Open Computer Management**
   - Right-click "This PC" or "My Computer"
   - Select "Manage"
   - Or type `compmgmt.msc` in Run (Win + R)

2. **Check account status**
   - Navigate to: `System Tools > Local Users and Groups > Users`
   - Double-click your imported account
   - In the "General" tab:
     - ? Ensure "Account is disabled" is **UNCHECKED**
     - ? Ensure "User cannot change password" is configured as needed

3. **Check group membership**
   - "Member Of" tab
   - Ensure the user is a member of the **"Users"** group
   - If needed, add them to the "Administrators" group (warning: grants full rights)

### Method 4: Via PowerShell (Advanced)

Run PowerShell **as Administrator**:

```powershell
# Enable the account
net user UserName /active:yes

# Grant local logon right
$userName = "UserName"
$tempFile = [System.IO.Path]::GetTempFileName()
secedit /export /cfg $tempFile /quiet
$content = Get-Content $tempFile
$sidString = (New-Object System.Security.Principal.NTAccount($userName)).Translate([System.Security.Principal.SecurityIdentifier]).Value
$content = $content -replace '(SeInteractiveLogonRight\s*=\s*)(.*)','$1$2,*' + $sidString
$content | Set-Content $tempFile
secedit /configure /db secedit.sdb /cfg $tempFile /quiet
Remove-Item $tempFile
Remove-Item secedit.sdb -Force -ErrorAction SilentlyContinue

# Restart to apply changes
Write-Host "Please restart your computer to apply the changes."
```

## Special Cases

### For domain-joined computers

If your computer is joined to an Active Directory domain, group policies may be enforced from the domain controller. In this case:

1. Contact your system administrator
2. Request that domain group policies allow local logon for this user
3. You may not be able to modify these settings locally

### For Windows Home Edition

Windows Home doesn't include `gpedit.msc`. Use:
- **Method 2** (secpol.msc) if available
- **Method 3** (Computer Management)
- **Method 4** (PowerShell)

## Final Verification

After applying the fixes:

1. ? **Restart your computer** (important!)
2. On the login screen, select the imported user
3. Enter the password (or leave blank if no password was set)

## If the Problem Persists

### Additional Checks

1. **Check Windows Event Logs**
   - Open "Event Viewer" (eventvwr.msc)
   - Go to: `Windows Logs > Security`
   - Look for events with ID 4625 (logon failure)
   - Read the details to identify the exact cause

2. **Reset the password**
   ```cmd
   net user UserName NewPassword
   ```

3. **Recreate the user profile**
   - Delete the imported user
   - Re-run OpenWizz import
   - Automatic fixes will be reapplied

## Prevention

For future imports, OpenWizz automatically configures:
- ? Account activation
- ? Account unlocking
- ? Local logon rights
- ? Profile permissions

If you still encounter issues, it's likely enterprise group policy restrictions that require administrative intervention.

## Support

For additional help:
1. Check OpenWizz logs in `%APPDATA%\OpenWizz\logs\`
2. Open an issue on GitHub: https://github.com/Sartome/OpenWizz/issues
3. Include details from Windows Event Logs
