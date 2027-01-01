var simply = require('ui/simply');

var Voice = {};

/**
 * Opens the shared input screen (voice and typing). The callback gets {err, failed, transcription}.
 * @param {Object} [labels] - {title, verb}: the screen's heading and its send key ('SEND', 'ADD').
 */
Voice.dictate = function(type, confirm, callback, labels) {
  type = type.toLowerCase();
  switch (type){
    case 'stop':
      simply.impl.voiceDictationStop();
      break;
    case 'start':
      if (typeof callback === 'undefined') {
        callback = confirm;
        confirm = true;
      }

      simply.impl.voiceDictationStart(callback, confirm, labels);
      break;
    default:
      console.log('Unsupported type passed to Voice.dictate');
  }
};

module.exports = Voice;
