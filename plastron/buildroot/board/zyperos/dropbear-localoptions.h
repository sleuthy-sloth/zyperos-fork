/* Dropbear's options where ZyperOS wants others than its own
 * (BR2_PACKAGE_DROPBEAR_LOCALOPTIONS_FILE appends this to localoptions.h). */

/* No RSA key under 2048 bits logs in: Dropbear's own limit is 1024, which is
 * too short today. The limit is Dropbear's, so it holds for a key from the
 * card's Developer folder, one ssh-copy-id put there, and one already on
 * the card. */
#define MIN_RSA_KEYLEN 2048
