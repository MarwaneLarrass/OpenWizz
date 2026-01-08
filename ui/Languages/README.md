# OpenWizz Language Files

This folder contains optional language customization files for OpenWizz.

## How to Use

1. **Built-in Languages**: OpenWizz includes English, French, Spanish, and German translations by default
2. **Custom Translations**: You can override any translation by creating a JSON file here
3. **File naming**: Use ISO 639-1 language codes: `en.json`, `fr.json`, `es.json`, `de.json`

## File Format

Create a JSON file with key-value pairs:

```json
{
    "App.Title": "Your Custom Title",
    "Menu.Profiles": "Custom Profiles Text",
    "Message.Success": "Custom Success Message"
}
```

## Supported Languages

| Code | Language | Native Name |
|------|----------|-------------|
| `en` | English | English |
| `fr` | French | Français |
| `es` | Spanish | Español |
| `de` | German | Deutsch |

## Available Translation Keys

See the LocalizationService.cs file for the complete list of translation keys.

Common categories:
- `App.*` - Application-level strings
- `Menu.*` - Menu items
- `Profiles.*` - Profile management
- `Operations.*` - Import/Export operations
- `Queue.*` - Queue management
- `Status.*` - Status messages
- `Message.*` - Dialog messages
- `Settings.*` - Settings page
- `Advanced.*` - Advanced features

## Auto-reload

Language files are loaded once at startup. Restart the application to apply changes.

---

**OpenWizz** - Profile Migration Tool
