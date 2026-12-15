# Security notes

This is a local desktop simulation program. It has no network
access, no server, no accounts, no telemetry, and it does not read
configuration files or environment variables. Its entire input
surface is:

- Command-line arguments (parsed in `src/main.cpp`, validated:
  numbers must parse fully and be finite, dates must be in range,
  unknown options are rejected with usage text and exit code 2).
- GUI input (mouse, wheel, keys, panel controls), all range-checked
  by the widgets and the camera/simulator setters.
- The `--capture` output path, written as a binary PPM at the
  user's explicit request. No other file is written.
- Vulkan driver interaction through the standard loader; shader
  bytecode is embedded in the binary (compiled from `shaders/`),
  never loaded from disk, so there is no shader-file parsing path.

Defensive measures in the code, each covered by tests where
applicable:

- Simulator inputs are validated: non-finite time intervals, zero
  steps, non-positive maximum step, non-positive mass and
  non-finite body state all throw `std::invalid_argument`; the
  body count is capped at 1,000 (`std::length_error` beyond it),
  bounding the O(N²) force loop.
- Camera distance, pitch and zoom are clamped to finite ranges;
  projection parameters are validated before use.
- Every `VkResult` in the renderer is checked; failures throw
  `std::runtime_error` naming the failing call instead of
  continuing with invalid handles. All Vulkan handles are
  initialised to `VK_NULL_HANDLE` and destroyed in reverse order
  of creation after `vkDeviceWaitIdle`.
- Validation layers are only requested when installed, and only
  with the explicit `--validation` flag.
- CI builds with `-Wall -Wextra -Wpedantic` warning-free, and runs
  the test suite under AddressSanitizer and UndefinedBehavior
  Sanitizer on every push and pull request.

There are no known security issues and no security rating is
claimed — earlier versions of this file invented scores and
controls that did not exist; that has been removed. If you find a
genuine issue, please open a GitHub issue on the repository.
