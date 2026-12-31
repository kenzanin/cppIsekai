.PHONY: all validate test search help

ANAM ?= anam-v2

all: validate

## validate: Check the facts in the anam store
validate:
	@$(ANAM) okf validate

test: validate

## search: Search project memory (e.g. make search q="auth")
search:
	@$(ANAM) okf search "$(q)"

help:
	@echo "Project Memory Commands:"
	@echo "  make validate       Check the facts in the anam store"
	@echo "  make search q=\"...\" Search project memory"
