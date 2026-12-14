# Uzebox packaging preference

Always distribute a single padded `.uze` containing its concatenated asset/data
payload, using packrom's `dependency=` support. Never require separate runtime
data files on the SD card. Intermediate build files are fine; deployment and
final download instructions must require only the `.uze`.
