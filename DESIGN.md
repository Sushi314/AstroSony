# Design

AstroSony uses one permanent dark appearance. Capture One and DaVinci Resolve inform its restrained density and hierarchy, not its workspace structure. The central image area remains dominant; supporting controls should be compact, legible and aligned. Avoid cards, pill controls, decorative graphics, dashboards and excessive whitespace. Use color for state and selection, not decoration. Keep diagnostic logs available on demand.

Starting palette: background `#0D0E10`, surfaces `#141518`, controls `#1B1D21`, hover `#25282D`, borders `#292C31`, primary text `#E0E2E5`, secondary text `#969AA3`, disabled text `#555961`, accent `#6195C9`. Centralize the actual styling, use consistent spacing and subdued borders, and style application-owned menus, tooltips and dialogs. Ensure visible keyboard focus, high-DPI readability and clear disabled/active states. Refine values against real screenshots at desktop and laptop sizes.

Controls must communicate actual capabilities. Identify the simulator explicitly and avoid presenting unfinished actions as functional. Sony settings will use supported, camera-reported choices and familiar photographic notation: shutter fractions or seconds, ISO values and f-numbers. BULB will use a separate duration in seconds. No-lens configurations must not imply an electronic aperture. The simulator's duration is shown in seconds. Dropdown arrows must remain visible without oversized controls. Preserve workspace preferences when implemented.

The discovery milestone distinguishes the physical Sony USB selection from the simulator; unsupported Sony settings, live view and capture remain unavailable. Its simulator interface was evaluated at 1920×1080 and 1366×768.

The current source adds a restrained blue keyboard-focus border and updates existing property controls in place to preserve focus. The rendered Release application was reviewed at 1920×1080 and 1366×768 with a synthetic capture. An initial minimum-size constraint and oversized progress bar were corrected by adjusting the layout spacing, minimum size and progress height. Screenshots from the review are in `build-review/ui-review/`.
