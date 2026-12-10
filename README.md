# Royal Quest Log Counter

A utility for parsing `.htm` combat logs from Royal Quest with kill/experience statistics and damage/DPS analysis.

## Features

- Load one or multiple `.htm` Royal Quest log files via the file dialog, path input, CLI arguments, or drag-and-drop.
- Handle truncated or unfinished tags at the end of a file.
- **Kills & Exp tab:**
  - Count monster kills and total experience points.
  - Filter results by time (`From` / `Until`).
  - Sort by monster name, number of kills, total experience, and experience per monster.
- **DPS tab:**
  - Parse damage events (`Цель:`) and group hits by target.
  - Split attacks into separate fights on gaps longer than 15 seconds.
  - View total damage, DPS, fight duration (seconds), and max hit per fight.
  - Filter fights to **Today** using the system date.
  - Handles the start of the new year when reading logs.

## Getting Started

- Pass `.htm` file paths as command-line arguments, enter a path and click **Analyze**, use **Browse...**, or drag and drop log files into the application window.

## Roadmap

- English combat log support alongside Russian logs.
