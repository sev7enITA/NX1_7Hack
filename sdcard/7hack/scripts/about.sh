#!/bin/sh
version=$(/mnt/mmc/7hack/bin/7h-ctl version)
popup_timeout "${version:-7Hack} by Fabrizio Degni." 5
