# Get Nikita's output --> type it --> remember its index

import argparse  # Read settings from cmd
import signal  # termination signal
import subprocess  # Run Nikita's CLI as a separate prgram
import sys  # Print errors, report if program ok.
import time  # Pause between calls (instead of checking constantly)
import math


# Split 1 reply into --> index and text while keeping spaces (_)

def splitReply(nikiOut):  # Handle NULL or ex: "0 Hello"

    if nikiOut.endswith("\r\n"):  # if nikiOut ends with windows line ending,
        nikiOut = nikiOut[:-2]  # remove last 2 characters

    elif nikiOut.endswith("\n"):  # Do same for Linux
        nikiOut = nikiOut[:-1]  # Remove the newline, -1 ensures we dont delete the space

    if nikiOut == "NULL":
        return None

    replyParts = nikiOut.split(" ", 1)  #Ex: [0 Hello] --> ["0", "Hello"]

    if len(replyParts) != 2 or replyParts[0] not in ("0", "1", "2", "3", "4"):  # Index should be 0-4, space after
        raise ValueError(f"Invalid detector response: {nikiOut!r}")

    if not replyParts[1] or not replyParts[1].isprintable():  # Space is ok, empty text or control chars arent
        raise ValueError(f"Invalid detector response: {nikiOut!r}")
    return int(replyParts[0]), replyParts[1]


# Run niki CLI --> get 1 reply
def askNiki(nikiPath, apiSpot, lastSeen, giveUpAfter):
    try:
        nikitaRun = subprocess.run(
            [nikiPath, "--IP", apiSpot, "--Latest-Index", str(lastSeen)],  # Send API adress and last index (from md)
            stdin=subprocess.DEVNULL, capture_output=True,  # Dont read keyboard input, just save CLI output
            encoding="utf-8", timeout=giveUpAfter,  # Read text, timeout so prgram doesnt wait forever
        )
    except subprocess.TimeoutExpired as oops:
        raise RuntimeError(f"Detector timed out after {giveUpAfter:g}s") from oops
    except (OSError, UnicodeError) as oops:
        raise RuntimeError(f"Could not run/read detector: {oops}") from oops
    if nikitaRun.returncode != 0:  # if not 0, CLI failed
        raise RuntimeError(f"Detector exited {nikitaRun.returncode}: {nikitaRun.stderr.strip()}")
    if nikitaRun.stderr:  # Keep errors seperate from text we type
        print(f"Detector: {nikitaRun.stderr.rstrip()}", file=sys.stderr)
    return splitReply(nikitaRun.stdout)


# Get reply --> type text --> save index --> wait
def keepChecking(nikiPath, apiSpot, sendWords, waitTime=0.1, giveUpAfter=5.0, stopAfter=None):
    lastSeen = 5  # Start at 5, havent processed anything yet (md)
    callsMade = 0
    while stopAfter is None or callsMade < stopAfter:  # Keep checking till Ctrl-C, unless we set a limit
        newStuff = askNiki(nikiPath, apiSpot, lastSeen, giveUpAfter)
        if newStuff is not None:  # if NULL, dont type anything
            thisIndex, wordsOut = newStuff
            if thisIndex != lastSeen:  # Skip same index so we dont type it twice
                sendWords(wordsOut)
                lastSeen = thisIndex  # Save after typing, 4 back to 0 still counts as new
        callsMade += 1  # Count calls even if NULL (for demo limit)
        if stopAfter is None or callsMade < stopAfter:
            time.sleep(waitTime)
    return lastSeen


# Setup keyboard (only for actual typing)
def getKeyboardBuddy():
    try:
        from pynput.keyboard import Controller
        keyboardBuddy = Controller()
    except Exception as oops:
        raise RuntimeError(f"Keyboard unavailable: install requirements.txt and use a supported desktop. {oops}") from oops
    return keyboardBuddy.type


# Read settings from cmd --> choose preview or typing --> start
def startClient(launchWords=None):
    menuBits = argparse.ArgumentParser(description="Read Nikita's CLI and type its text.")
    menuBits.add_argument("--detector", default="chord-detect", help="Nikita's executable name or path")
    menuBits.add_argument("--api", default="http://127.0.0.1:8080", help="API address passed to the detector")
    menuBits.add_argument("--interval", type=float, default=0.1, help="seconds between calls")
    menuBits.add_argument("--timeout", type=float, default=5.0, help="seconds allowed per call")
    menuBits.add_argument("--max-polls", dest="stopAfter", type=int, help="optional call limit for demos")  # Only limit calls if testing a set amt
    runMode = menuBits.add_mutually_exclusive_group()  # Pick 1, typing or preview
    runMode.add_argument("--type", dest="typeWords", action="store_true", help="type into the focused application")
    runMode.add_argument("--dry-run", action="store_true", help="preview text instead this is the default")
    menuBits.add_argument("--start-delay", dest="startWait", type=float, default=3.0, help="seconds to focus an editor before typing")
    launchStuff = menuBits.parse_args(launchWords)
    for waitValue in (launchStuff.interval, launchStuff.timeout, launchStuff.startWait):
        if not math.isfinite(waitValue) or waitValue <= 0:  # Wait time needs to be positive and finite
            menuBits.error("waiting times must be positive finite numbers")
    if launchStuff.stopAfter is not None and launchStuff.stopAfter <= 0:
        menuBits.error("--max-polls must be a positive integer")

    # Handle SIGTERM same as Ctrl-C
    def stopClient(signalNumber, currentFrame):
        raise KeyboardInterrupt
    oldStop = signal.signal(signal.SIGTERM, stopClient)  # Save old handler, put it back after
    try:
        if launchStuff.typeWords:
            sendWords = getKeyboardBuddy()
            print(f"Typing starts in {launchStuff.startWait:g}s. Focus a text field then use Ctrl-C here to stop the client.", file=sys.stderr, flush=True)
            time.sleep(launchStuff.startWait)  # Gives time to click where u want text
        else:
            sendWords = lambda wordsOut: print(repr(wordsOut), flush=True)  #Ex: ' ' shows 1 space in preview
        keepChecking(launchStuff.detector, launchStuff.api, sendWords, launchStuff.interval, launchStuff.timeout, launchStuff.stopAfter)
    except KeyboardInterrupt:
        print("Stopped.", file=sys.stderr)
        return 0
    except Exception as oops:  # Stop if error, trying again might type same text twice
        print(f"Error: {oops}", file=sys.stderr)
        return 1
    finally:
        signal.signal(signal.SIGTERM, oldStop)
    return 0



if __name__ == "__main__":
    sys.exit(startClient())
