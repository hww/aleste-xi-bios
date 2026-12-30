CC     ?= cc
CFLAGS ?= -O2 -Wall -Wextra

TOOLS       = mkrom mkdos geninc aleste-dap mkdbg bin2font inc2h
DAP_SRC     = $(abspath ../.vscode/aleste-dap)
WSL_EXT     = $(HOME)/.vscode-server/extensions/local.aleste-dap-0.1.0
DAP_STAMP   = .dap-installed

.PHONY: all clean install-dap

all: $(TOOLS) msxdisk/make_msxdisk $(DAP_STAMP)

aleste-dap: aleste-dap.c ../deps/z80ex/z80ex_dasm.c
	$(CC) $(CFLAGS) -I../deps/z80ex -I../deps/z80ex/include $^ -o $@

%: %.c
	$(CC) $(CFLAGS) -I../deps/z80ex -I../deps/z80ex/include $^ -o $@

msxdisk/make_msxdisk: $(wildcard msxdisk/*.c msxdisk/*.h msxdisk/Makefile)
	$(MAKE) -C msxdisk

$(DAP_STAMP): aleste-dap
	@if [ -d "$(HOME)/.vscode-server/extensions" ]; then \
		ln -sfn "$(DAP_SRC)" "$(WSL_EXT)"; \
	fi
	@if command -v cmd.exe >/dev/null 2>&1; then \
		WIN_HOME=$$(wslpath "$$(cmd.exe /c "echo %USERPROFILE%" 2>/dev/null | tr -d '\r')" 2>/dev/null); \
		if [ -n "$$WIN_HOME" ] && [ -d "$$WIN_HOME/.vscode/extensions" ]; then \
			rm -rf "$$WIN_HOME/.vscode/extensions/local.aleste-dap-0.1.0"; \
			cp -r "$(DAP_SRC)" "$$WIN_HOME/.vscode/extensions/local.aleste-dap-0.1.0"; \
		fi; \
	fi
	@touch $@

install-dap: $(DAP_STAMP)

clean:
	rm -f $(TOOLS) $(DAP_STAMP)
	$(MAKE) -C msxdisk clean