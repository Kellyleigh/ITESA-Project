# ITESA Project – Real-Time Embedded Systems

A C-based real-time systems project demonstrating multitasking, task scheduling, synchronisation, and inter-task communication using FreeRTOS.

The repository contains three practical applications developed with the FreeRTOS Windows port. Each application simulates a different real-time system and demonstrates how concurrent tasks can coordinate shared data, process events, and generate logs.

## Project Overview

The project is divided into three applications.

### Question 1 – Smart Parking Management System

A simulated parking management system that tracks vehicle arrivals, parking availability, and vehicle departures.

**Features:**
- Manages 20 simulated parking slots.
- Assigns available parking spaces to arriving vehicles.
- Supports separate VIP and normal vehicle queues.
- Prioritises VIP vehicle arrivals.
- Simulates vehicle entry and exit events.
- Uses a mutex to protect shared parking-slot data.
- Records parking activity and availability updates.
- Outputs logs to the console and `parking_log.txt`.

**Concepts demonstrated:**
- FreeRTOS tasks
- Queues and priority handling
- Mutex synchronisation
- Shared resource management
- Event-driven processing

### Question 2 – Industrial Plant Monitoring System

A simulated monitoring application that tracks pressure and vibration readings within an industrial environment.

**Features:**
- Simulates pressure readings in kilopascals (kPa).
- Simulates vibration readings in g.
- Introduces random variations to represent changing sensor readings.
- Uses separate tasks for pressure and vibration updates.
- Displays current readings periodically.
- Logs monitoring data to the console and `plant_log.txt`.
- Protects shared sensor values using a mutex.

**Concepts demonstrated:**
- Concurrent sensor simulation
- Periodic task execution
- Shared data synchronisation
- Real-time monitoring
- File-based logging

### Question 3 – Traffic Light Control System

A simulated traffic intersection controller that manages traffic lights for north-south and east-west directions.

**Features:**
- Controls two sets of traffic lights.
- Simulates red, yellow, and green light states.
- Uses timed phases to coordinate the intersection.
- Prevents conflicting green-light states through its phase sequence.
- Displays current intersection states.
- Records state transitions in `traffic_log.txt`.
- Uses a mutex to protect shared intersection state and a queue for logging.

**Concepts demonstrated:**
- Real-time task scheduling
- State management
- Task coordination
- Queues and mutexes
- Timed execution

## Technologies and Tools

- **C** – Application development
- **FreeRTOS** – Real-time operating system kernel
- **FreeRTOS Windows Port** – Running the RTOS applications in a Windows environment
- **Microsoft Visual Studio** – Project configuration and compilation
- **Windows x64** – Target development environment

## Repository Structure

```text
ITESA-Project/
│
├── ITESA4-34_PROJECT_Q1_EDUV5828234/
│   ├── main.c
│   └── Visual Studio project files
│
├── ITESA4-34_PROJECT_Q2_EDUV5828234/
│   ├── main.c
│   └── Visual Studio project files
│
├── ITESA4-34_PROJECT_Q3_EDUV5828234/
│   ├── main.c
│   └── Visual Studio project files
│
├── ITESA4-34 - Project - Online - EDUV5828234.pdf
│
└── README.md
```

The repository also contains generated Visual Studio files, build outputs, and application log files that are not required to understand the source code.

## Getting Started

### Prerequisites

- Windows
- Microsoft Visual Studio with C++ desktop development tools
- FreeRTOS kernel source code
- FreeRTOS Windows port (MSVC/MingW)
- A suitable `FreeRTOSConfig.h` configuration

### 1. Clone the repository

```bash
git clone https://github.com/Kellyleigh/ITESA-Project.git
cd ITESA-Project
```

### 2. Set up FreeRTOS

The Visual Studio project files reference FreeRTOS files from a local installation rather than including a self-contained FreeRTOS dependency in the repository.

Install or obtain the appropriate FreeRTOS kernel and Windows port, then configure the project include directories and source-file paths.

The existing Visual Studio project files contain machine-specific FreeRTOS paths. These must be updated to match your local installation.

### 3. Open a project

Open the relevant `.sln` file in Visual Studio:

- Question 1: Parking Management System
- Question 2: Industrial Plant Monitoring System
- Question 3: Traffic Light Control System

### 4. Configure and build

Select an appropriate x64 configuration and ensure that:

- FreeRTOS source files are included.
- The correct Windows port is configured.
- `FreeRTOSConfig.h` is available.
- The required heap implementation is included.
- Include and library directories point to valid locations.

Build and run each application from Visual Studio.

## Application Behaviour

Each application is configured as a short demonstration that runs for approximately 60 seconds before initiating scheduler shutdown.

The applications produce console output and, where file logging is configured, write their activity to a corresponding log file:

| Application | Log file |
|---|---|
| Parking Management | `parking_log.txt` |
| Plant Monitoring | `plant_log.txt` |
| Traffic Light Control | `traffic_log.txt` |

The generated logs are runtime outputs and may be overwritten when an application runs again.

## Key Learning Areas

This project demonstrates practical experience with:

- Real-time operating system concepts
- Concurrent programming in C
- Task creation and scheduling
- Inter-task communication
- Queue-based event processing
- Mutexes and shared resource protection
- Periodic and timed tasks
- State transitions
- Console and file-based logging
- Simulating real-world systems

## Limitations

- The applications simulate real-world systems and do not interface with actual parking sensors, industrial equipment, or traffic lights.
- The FreeRTOS dependency is external and must be configured locally.
- The existing Visual Studio project configuration contains machine-specific paths.
- The applications are demonstration implementations rather than production-ready control systems.

## Author

**Kelly-Leigh England(Fourie)**

GitHub: [@Kellyleigh](https://github.com/Kellyleigh)

---

*An academic real-time systems project exploring multitasking, synchronisation, and FreeRTOS through three simulated applications.*
