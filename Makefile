BIN    := $(HOME)/.local/bin/control-lite
LABEL  := local.control-lite
PLIST  := $(HOME)/Library/LaunchAgents/$(LABEL).plist
DOMAIN := gui/$(shell id -u)
CFLAGS := -O2 -Wall -Wextra

# A fixed signing identity keeps the Accessibility grant valid across rebuilds.
# Falls back to ad hoc signing ("-"), which needs a new grant after every rebuild.
SIGN_ID ?= $(or $(shell security find-identity -v -p codesigning | awk 'NR==1 && $$2 ~ /^[0-9A-F]+$$/ {print $$2}'),-)

control-lite: control-lite.c
	$(CC) $(CFLAGS) -o $@ $< -framework ApplicationServices
	codesign -f -s $(SIGN_ID) -i $(LABEL) $@

test: test.c control-lite.c
	$(CC) $(CFLAGS) -Wno-unused-variable -o test-bin test.c -framework ApplicationServices
	./test-bin

install: control-lite
	mkdir -p $(dir $(BIN)) $(dir $(PLIST))
	-launchctl bootout $(DOMAIN)/$(LABEL) 2>/dev/null
	cp control-lite $(BIN)
	sed -e 's|@BIN@|$(BIN)|' -e 's|@LABEL@|$(LABEL)|' launchagent.plist > $(PLIST)
	launchctl bootstrap $(DOMAIN) $(PLIST)

uninstall:
	-launchctl bootout $(DOMAIN)/$(LABEL)
	rm -f $(PLIST) $(BIN)
	hidutil property --set '{"UserKeyMapping":[]}' >/dev/null

clean:
	rm -f control-lite test-bin

.PHONY: test install uninstall clean
