#!/bin/bash
set -e

echo "DOS Finder Docker Environment"
echo "=============================="

if [ "$1" = "build" ]; then
    # Build the project
    make build
    
elif [ "$1" = "run" ]; then
    # Run in dosbox (requires DOSBox installed)
    if command -v dosbox &> /dev/null; then
        ./finder.exe
    else
        echo "DOSBox not found. Using regular executable."
        ./finder.exe
    fi
    
elif [ "$1" = "docker-run" ]; then
    # Run inside Docker container
    docker run --rm -it dos-finder:latest
    
fi

echo "Done"
