#!/usr/bin/env python3

import os
import re

# Имя итогового файла
OUTPUT_FILE = "combined_code.txt"

def clean_code(content, ext):
    """
    Удаляет комментарии и пустые строки для C/C++/SV/ASM.
    """
    # 1. Удаляем многострочные комментарии /* ... */ (актуально для C, C++, SV)
    if ext in (".sv", ".h", ".c", ".cpp"):
        content = re.sub(r'/\*.*?\*/', '', content, flags=re.DOTALL)
        # Удаляем однострочные комментарии // ... (сохраняя URL вида http://)
        content = re.sub(r'(?<!:)//.*', '', content)
    
    # 2. Для ассемблера и инклюдов удаляем комментарии после ;
    if ext in (".asm", ".inc"):
        content = re.sub(r';.*', '', content)

    lines = content.splitlines()
    cleaned_lines = []

    for line in lines:
        stripped = line.strip()
        if not stripped:
            continue
        cleaned_lines.append(line)

    return "\n".join(cleaned_lines)

def main():
    pwd = os.getcwd()
    valid_exts = (".sv", ".asm", ".h", ".inc", ".c", ".cpp", ".hex")

    with open(OUTPUT_FILE, "w", encoding="utf-8") as outfile:
        for root, dirs, files in os.walk(pwd):
            # Пропускаем каталоги build/ и скрытые папки (.git и т.д.)
            dirs[:] = [d for d in dirs if d != "build" and not d.startswith(".")]

            for file in sorted(files):
                if file == OUTPUT_FILE or not file.endswith(valid_exts):
                    continue

                full_path = os.path.join(root, file)
                rel_path = os.path.relpath(full_path, pwd)
                ext = os.path.splitext(file)[1].lower()

                try:
                    with open(full_path, "r", encoding="utf-8") as infile:
                        content = infile.read()

                    # Применяем очистку ко всем файлам, кроме .hex
                    if ext != ".hex":
                        content = clean_code(content, ext)

                    outfile.write(f"\n// === FILE: {rel_path} ===\n")
                    outfile.write(content)
                    outfile.write("\n")
                    print(f"Обработан: {rel_path}")

                except Exception as e:
                    print(f"Ошибка при чтении {rel_path}: {e}")

if __name__ == "__main__":
    main()
