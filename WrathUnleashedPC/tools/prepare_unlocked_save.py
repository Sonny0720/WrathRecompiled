"""Prepare an independent save tree; the title itself writes/signs progress."""
from pathlib import Path
import shutil
ROOT=Path(__file__).resolve().parents[1]
source=ROOT/'SaveData';destination=ROOT/'SaveDataUnlocked'
if destination.exists():raise SystemExit('SaveDataUnlocked already exists; refusing to overwrite it.')
shutil.copytree(source,destination,ignore=shutil.ignore_patterns('Partition*.img','Cache-before-*','relaunch-*.bin'))
print('Prepared separate save directory:',destination)
